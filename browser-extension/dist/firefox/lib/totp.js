/**
 * SchichtID TOTP Engine — RFC 4226 / RFC 6238
 * Uses Web Crypto API (available in all modern browsers + extension service workers).
 * No external dependencies.
 */

// ── Base32 decoder ────────────────────────────────────────────────────────────
const BASE32_CHARS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ234567';

function base32Decode(input) {
  const str = input.toUpperCase().replace(/=+$/, '').replace(/\s/g, '');
  let bits = 0;
  let bitsCount = 0;
  const bytes = [];
  for (const ch of str) {
    const val = BASE32_CHARS.indexOf(ch);
    if (val < 0) throw new Error(`Invalid base32 char: ${ch}`);
    bits = (bits << 5) | val;
    bitsCount += 5;
    if (bitsCount >= 8) {
      bitsCount -= 8;
      bytes.push((bits >> bitsCount) & 0xff);
    }
  }
  return new Uint8Array(bytes);
}

// ── Counter → 8-byte big-endian buffer ───────────────────────────────────────
function counterToBuffer(counter) {
  const buf = new Uint8Array(8);
  let c = counter;
  for (let i = 7; i >= 0; i--) {
    buf[i] = c & 0xff;
    c = Math.floor(c / 256);
  }
  return buf;
}

// ── HMAC-SHA1 via Web Crypto ──────────────────────────────────────────────────
async function hmacSHA1(keyBytes, data) {
  const key = await crypto.subtle.importKey(
    'raw', keyBytes,
    { name: 'HMAC', hash: 'SHA-1' },
    false, ['sign']
  );
  const sig = await crypto.subtle.sign('HMAC', key, data);
  return new Uint8Array(sig);
}

// ── Dynamic truncation → N digits ────────────────────────────────────────────
function truncate(hmac, digits) {
  const offset = hmac[hmac.length - 1] & 0x0f;
  const code = ((hmac[offset]     & 0x7f) << 24) |
               ((hmac[offset + 1] & 0xff) << 16) |
               ((hmac[offset + 2] & 0xff) << 8)  |
               ((hmac[offset + 3] & 0xff));
  return String(code % (10 ** digits)).padStart(digits, '0');
}

// ── Public API ────────────────────────────────────────────────────────────────

/**
 * Generate a TOTP code for the given secret.
 * @param {string} secret  Base32-encoded TOTP secret
 * @param {object} opts    { period: 30, digits: 6, algorithm: 'SHA-1', timestamp: Date.now() }
 * @returns {Promise<{code: string, remaining: number, progress: number}>}
 */
export async function generateTOTP(secret, opts = {}) {
  const period    = opts.period    ?? 30;
  const digits    = opts.digits    ?? 6;
  const now       = opts.timestamp ?? Date.now();
  const epoch     = Math.floor(now / 1000);
  const counter   = Math.floor(epoch / period);
  const remaining = period - (epoch % period);
  const progress  = remaining / period;        // 1.0 → 0.0

  const keyBytes  = base32Decode(secret);
  const counterBuf = counterToBuffer(counter);
  const hmac      = await hmacSHA1(keyBytes, counterBuf);
  const code      = truncate(hmac, digits);

  return { code, remaining, progress };
}

/**
 * Parse an otpauth:// URI into account metadata.
 * @param {string} uri   otpauth://totp/Label?secret=XXX&issuer=YYY&...
 * @returns {{ type, label, issuer, secret, period, digits, algorithm }}
 */
export function parseOtpauthUri(uri) {
  const url = new URL(uri);
  if (url.protocol !== 'otpauth:') throw new Error('Not an otpauth URI');
  const type   = url.host;                             // 'totp' or 'hotp'
  const label  = decodeURIComponent(url.pathname.slice(1));
  const params = url.searchParams;
  const issuer = params.get('issuer') || label.split(':')[0] || '';
  const accountName = label.includes(':') ? label.split(':')[1].trim() : label;
  return {
    type,
    label: accountName,
    issuer,
    secret: (params.get('secret') || '').toUpperCase(),
    period: parseInt(params.get('period') || '30', 10),
    digits: parseInt(params.get('digits') || '6', 10),
    algorithm: params.get('algorithm') || 'SHA1',
  };
}

/**
 * Build an otpauth:// URI from account metadata.
 */
export function buildOtpauthUri({ issuer, label, secret, period = 30, digits = 6 }) {
  const encodedLabel = encodeURIComponent(issuer ? `${issuer}:${label}` : label);
  const params = new URLSearchParams({ secret, issuer, period, digits });
  return `otpauth://totp/${encodedLabel}?${params}`;
}

/**
 * Validate that a base32 secret is well-formed.
 */
export function validateSecret(secret) {
  try {
    const decoded = base32Decode(secret);
    return decoded.length >= 10; // at least 80 bits
  } catch {
    return false;
  }
}

/**
 * Generate a cryptographically random base32 secret (160 bits = 32 chars).
 */
export async function generateSecret(bytes = 20) {
  const raw = crypto.getRandomValues(new Uint8Array(bytes));
  let result = '';
  for (let i = 0; i < raw.length; ) {
    const b0 = raw[i++] ?? 0, b1 = raw[i++] ?? 0,
          b2 = raw[i++] ?? 0, b3 = raw[i++] ?? 0,
          b4 = raw[i++] ?? 0;
    result += BASE32_CHARS[(b0 >> 3) & 31];
    result += BASE32_CHARS[((b0 & 7) << 2) | (b1 >> 6)];
    result += BASE32_CHARS[(b1 >> 1) & 31];
    result += BASE32_CHARS[((b1 & 1) << 4) | (b2 >> 4)];
    result += BASE32_CHARS[((b2 & 15) << 1) | (b3 >> 7)];
    result += BASE32_CHARS[(b3 >> 2) & 31];
    result += BASE32_CHARS[((b3 & 3) << 3) | (b4 >> 5)];
    result += BASE32_CHARS[b4 & 31];
  }
  return result.slice(0, Math.ceil(bytes * 8 / 5));
}
