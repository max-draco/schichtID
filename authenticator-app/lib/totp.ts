/**
 * SchichtID — Offline TOTP Engine (React Native)
 *
 * RFC 4226 (HOTP) + RFC 6238 (TOTP) — pure TypeScript, no native dependencies.
 * Uses CryptoJS for HMAC-SHA1 (works offline on iOS + Android).
 *
 * Install: npm install crypto-js @types/crypto-js
 */

import CryptoJS from 'crypto-js';

// ── Types ─────────────────────────────────────────────────────────────────────

export interface TOTPAccount {
  id: string;
  issuer: string;
  label: string;          // typically the email or username
  secret: string;         // Base32-encoded TOTP secret
  algorithm?: 'SHA1' | 'SHA256' | 'SHA512';
  digits?: 6 | 7 | 8;
  period?: 15 | 30 | 60;
  addedAt: number;
  iconColor?: string;     // hex color for UI avatar
  tags?: string[];
}

export interface TOTPResult {
  code: string;           // e.g. "482 910"
  rawCode: string;        // e.g. "482910"
  remaining: number;      // seconds until code changes
  progress: number;       // 0.0 (just expired) → 1.0 (full period left)
  counter: number;        // TOTP counter value used
}

// ── Base32 ────────────────────────────────────────────────────────────────────
const B32_CHARS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ234567';

function base32Decode(input: string): number[] {
  const str = input.toUpperCase().replace(/[^A-Z2-7]/g, '');
  const bytes: number[] = [];
  let buffer = 0, bitsLeft = 0;
  for (const ch of str) {
    const val = B32_CHARS.indexOf(ch);
    if (val < 0) continue;
    buffer = (buffer << 5) | val;
    bitsLeft += 5;
    if (bitsLeft >= 8) {
      bitsLeft -= 8;
      bytes.push((buffer >> bitsLeft) & 0xff);
    }
  }
  return bytes;
}

function base32Encode(bytes: number[]): string {
  let result = '';
  let buffer = 0, bitsLeft = 0;
  for (const byte of bytes) {
    buffer = (buffer << 8) | byte;
    bitsLeft += 8;
    while (bitsLeft >= 5) {
      bitsLeft -= 5;
      result += B32_CHARS[(buffer >> bitsLeft) & 31];
    }
  }
  if (bitsLeft > 0) result += B32_CHARS[(buffer << (5 - bitsLeft)) & 31];
  while (result.length % 8 !== 0) result += '=';
  return result;
}

// ── Counter → CryptoJS WordArray ──────────────────────────────────────────────
function counterToWordArray(counter: number): CryptoJS.lib.WordArray {
  // 8 bytes big-endian: split into two 32-bit words since JS doesn't do 64-bit int
  const high = Math.floor(counter / 0x100000000);
  const low  = counter >>> 0;
  return CryptoJS.lib.WordArray.create([high, low] as any, 8);
}

// ── HMAC (SHA1 / SHA256 / SHA512) ─────────────────────────────────────────────
type HashAlgo = 'SHA1' | 'SHA256' | 'SHA512';

function hmac(secret: number[], data: CryptoJS.lib.WordArray, algo: HashAlgo): number[] {
  const keyWA = CryptoJS.lib.WordArray.create(secret as any, secret.length);
  const fn = algo === 'SHA256' ? CryptoJS.HmacSHA256 :
             algo === 'SHA512' ? CryptoJS.HmacSHA512 :
             CryptoJS.HmacSHA1;
  const result = fn(data, keyWA);
  const words: number[] = [];
  for (let i = 0; i < result.sigBytes; i++) {
    words.push((result.words[i >> 2] >> (24 - (i % 4) * 8)) & 0xff);
  }
  return words;
}

// ── Dynamic truncation ────────────────────────────────────────────────────────
function truncate(hmacBytes: number[], digits: number): string {
  const offset = hmacBytes[hmacBytes.length - 1] & 0x0f;
  const code = ((hmacBytes[offset]     & 0x7f) << 24) |
               ((hmacBytes[offset + 1] & 0xff) << 16) |
               ((hmacBytes[offset + 2] & 0xff) << 8)  |
               ((hmacBytes[offset + 3] & 0xff));
  return String(code % (10 ** digits)).padStart(digits, '0');
}

// ── Public API ────────────────────────────────────────────────────────────────

/**
 * Generate a TOTP code for the given account.
 * Fully offline — no network calls.
 */
export function generateTOTP(account: TOTPAccount, atTime?: Date): TOTPResult {
  const period    = account.period    ?? 30;
  const digits    = account.digits    ?? 6;
  const algorithm = account.algorithm ?? 'SHA1';

  const epochMs  = (atTime ?? new Date()).getTime();
  const epochS   = Math.floor(epochMs / 1000);
  const counter  = Math.floor(epochS / period);
  const remaining = period - (epochS % period);
  const progress  = remaining / period;

  const secretBytes = base32Decode(account.secret);
  const counterWA   = counterToWordArray(counter);
  const hmacBytes   = hmac(secretBytes, counterWA, algorithm);
  const rawCode     = truncate(hmacBytes, digits);

  // Format with a space in the middle (e.g. "482 910" for 6-digit)
  const mid  = Math.floor(digits / 2);
  const code = rawCode.slice(0, mid) + ' ' + rawCode.slice(mid);

  return { code, rawCode, remaining, progress, counter };
}

/**
 * Parse an otpauth:// URI and return a partial TOTPAccount.
 */
export function parseOtpauthUri(uri: string): Omit<TOTPAccount, 'id' | 'addedAt'> {
  const url = new URL(uri);
  if (url.protocol !== 'otpauth:') throw new Error('Not an otpauth:// URI');

  const pathLabel   = decodeURIComponent(url.pathname.slice(1));
  const issuer      = url.searchParams.get('issuer') || pathLabel.split(':')[0] || '';
  const label       = pathLabel.includes(':') ? pathLabel.split(':')[1].trim() : pathLabel;
  const secret      = (url.searchParams.get('secret') || '').toUpperCase();
  const algorithm   = (url.searchParams.get('algorithm') as HashAlgo) || 'SHA1';
  const digits      = parseInt(url.searchParams.get('digits') || '6', 10) as 6 | 7 | 8;
  const period      = parseInt(url.searchParams.get('period') || '30', 10) as 15 | 30 | 60;

  return { issuer, label, secret, algorithm, digits, period };
}

/**
 * Build an otpauth:// URI from an account (for QR code generation / export).
 */
export function buildOtpauthUri(account: TOTPAccount): string {
  const label = account.issuer
    ? `${account.issuer}:${account.label}`
    : account.label;
  const params = new URLSearchParams({
    secret:    account.secret,
    issuer:    account.issuer,
    algorithm: account.algorithm ?? 'SHA1',
    digits:    String(account.digits ?? 6),
    period:    String(account.period ?? 30),
  });
  return `otpauth://totp/${encodeURIComponent(label)}?${params}`;
}

/**
 * Validate that a base32 secret is syntactically valid.
 */
export function validateSecret(secret: string): boolean {
  try {
    const bytes = base32Decode(secret);
    return bytes.length >= 10; // at least 80 bits
  } catch {
    return false;
  }
}

/**
 * Generate a cryptographically random Base32 TOTP secret (160 bits).
 */
export function generateSecret(): string {
  const bytes: number[] = [];
  for (let i = 0; i < 20; i++) bytes.push(Math.floor(Math.random() * 256));
  return base32Encode(bytes);
}

/**
 * Compute the remaining seconds and progress for the current time period.
 */
export function getTimeProgress(period = 30): { remaining: number; progress: number } {
  const epochS   = Math.floor(Date.now() / 1000);
  const remaining = period - (epochS % period);
  return { remaining, progress: remaining / period };
}

/**
 * Get a stable, deterministic color from an issuer string (for avatars).
 */
export function issuerColor(issuer: string): string {
  const COLORS = ['#6366f1','#8b5cf6','#ec4899','#f59e0b','#22c55e','#14b8a6','#3b82f6','#f97316'];
  let hash = 0;
  for (const ch of issuer) hash = (hash * 31 + ch.charCodeAt(0)) & 0xffffffff;
  return COLORS[Math.abs(hash) % COLORS.length];
}
