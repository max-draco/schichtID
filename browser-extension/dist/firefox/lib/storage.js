/**
 * SchichtID Extension — Encrypted Storage
 *
 * All account data is encrypted with AES-256-GCM before being written to
 * chrome.storage.local. The encryption key is derived from a user PIN via
 * PBKDF2 (100k iterations, SHA-256) and stored in sessionStorage so it
 * survives popup close/open but is wiped on browser restart.
 *
 * Storage layout (chrome.storage.local):
 *   schichtid_accounts  → EncryptedBlob  (TOTP accounts list)
 *   schichtid_config    → EncryptedBlob  (server URL, session token)
 *   schichtid_salt      → hex string     (PBKDF2 salt — NOT secret)
 *   schichtid_locked    → boolean
 */

const ACCOUNTS_KEY = 'schichtid_accounts';
const CONFIG_KEY   = 'schichtid_config';
const SALT_KEY     = 'schichtid_salt';
const SESSION_KEY  = 'schichtid_vault_key'; // sessionStorage key for derived key

// ── Key derivation ────────────────────────────────────────────────────────────

async function getSalt() {
  const { [SALT_KEY]: saltHex } = await chrome.storage.local.get(SALT_KEY);
  if (saltHex) return hexToBytes(saltHex);
  const salt = crypto.getRandomValues(new Uint8Array(16));
  await chrome.storage.local.set({ [SALT_KEY]: bytesToHex(salt) });
  return salt;
}

export async function deriveKey(pin) {
  const salt = await getSalt();
  const pinKey = await crypto.subtle.importKey(
    'raw', new TextEncoder().encode(pin),
    { name: 'PBKDF2' }, false, ['deriveKey']
  );
  const aesKey = await crypto.subtle.deriveKey(
    { name: 'PBKDF2', salt, iterations: 100_000, hash: 'SHA-256' },
    pinKey,
    { name: 'AES-GCM', length: 256 },
    true, ['encrypt', 'decrypt']
  );
  // Cache exported key bytes in sessionStorage for popup reopens
  const exported = await crypto.subtle.exportKey('raw', aesKey);
  sessionStorage.setItem(SESSION_KEY, bytesToHex(new Uint8Array(exported)));
  return aesKey;
}

async function getSessionKey() {
  const hex = sessionStorage.getItem(SESSION_KEY);
  if (!hex) return null;
  const keyBytes = hexToBytes(hex);
  return crypto.subtle.importKey('raw', keyBytes, { name: 'AES-GCM', length: 256 }, false, ['encrypt', 'decrypt']);
}

export async function isUnlocked() {
  return sessionStorage.getItem(SESSION_KEY) !== null;
}

export function lock() {
  sessionStorage.removeItem(SESSION_KEY);
}

// ── Encrypt / Decrypt ─────────────────────────────────────────────────────────

async function encrypt(key, plaintext) {
  const iv   = crypto.getRandomValues(new Uint8Array(12));
  const data = new TextEncoder().encode(JSON.stringify(plaintext));
  const ct   = await crypto.subtle.encrypt({ name: 'AES-GCM', iv }, key, data);
  return { iv: bytesToHex(iv), ct: bytesToHex(new Uint8Array(ct)) };
}

async function decrypt(key, blob) {
  const iv = hexToBytes(blob.iv);
  const ct = hexToBytes(blob.ct);
  const pt = await crypto.subtle.decrypt({ name: 'AES-GCM', iv }, key, ct);
  return JSON.parse(new TextDecoder().decode(pt));
}

// ── Public API ────────────────────────────────────────────────────────────────

/**
 * Returns true if a vault key exists in session (vault is unlocked).
 * Returns null if no storage key has been set yet (first run).
 */
export async function vaultStatus() {
  const { [SALT_KEY]: salt } = await chrome.storage.local.get(SALT_KEY);
  if (!salt) return 'first_run';
  return (await isUnlocked()) ? 'unlocked' : 'locked';
}

/** Unlock vault with PIN. Returns false if wrong PIN. */
export async function unlock(pin) {
  const key = await deriveKey(pin);
  // Verify by trying to decrypt accounts
  const { [ACCOUNTS_KEY]: blob } = await chrome.storage.local.get(ACCOUNTS_KEY);
  if (!blob) return true; // first run — nothing to verify against
  try {
    await decrypt(key, blob);
    return true;
  } catch {
    lock();
    return false;
  }
}

/** Save TOTP accounts list (array of account objects). */
export async function saveAccounts(accounts) {
  const key = await getSessionKey();
  if (!key) throw new Error('Vault is locked');
  const blob = await encrypt(key, accounts);
  await chrome.storage.local.set({ [ACCOUNTS_KEY]: blob });
}

/** Load TOTP accounts list. */
export async function loadAccounts() {
  const key = await getSessionKey();
  if (!key) throw new Error('Vault is locked');
  const { [ACCOUNTS_KEY]: blob } = await chrome.storage.local.get(ACCOUNTS_KEY);
  if (!blob) return [];
  return decrypt(key, blob);
}

/** Save config (serverUrl, sessionToken, etc.). */
export async function saveConfig(config) {
  const key = await getSessionKey();
  if (!key) throw new Error('Vault is locked');
  const blob = await encrypt(key, config);
  await chrome.storage.local.set({ [CONFIG_KEY]: blob });
}

/** Load config. Returns {} if not set. */
export async function loadConfig() {
  const key = await getSessionKey();
  if (!key) throw new Error('Vault is locked');
  const { [CONFIG_KEY]: blob } = await chrome.storage.local.get(CONFIG_KEY);
  if (!blob) return {};
  return decrypt(key, blob);
}

/** Add a single TOTP account. */
export async function addAccount(account) {
  const accounts = await loadAccounts();
  const existing = accounts.findIndex(a => a.id === account.id);
  if (existing >= 0) accounts[existing] = account;
  else accounts.push({ ...account, id: account.id || crypto.randomUUID(), addedAt: Date.now() });
  await saveAccounts(accounts);
}

/** Remove a TOTP account by id. */
export async function removeAccount(id) {
  const accounts = await loadAccounts();
  await saveAccounts(accounts.filter(a => a.id !== id));
}

/** Reorder accounts. */
export async function reorderAccounts(orderedIds) {
  const accounts = await loadAccounts();
  const map = Object.fromEntries(accounts.map(a => [a.id, a]));
  await saveAccounts(orderedIds.map(id => map[id]).filter(Boolean));
}

/** Reset vault — wipe all extension storage. */
export async function resetVault() {
  await chrome.storage.local.clear();
  lock();
}

// ── Utilities ─────────────────────────────────────────────────────────────────
function bytesToHex(bytes) {
  return Array.from(bytes).map(b => b.toString(16).padStart(2, '0')).join('');
}
function hexToBytes(hex) {
  const arr = [];
  for (let i = 0; i < hex.length; i += 2) arr.push(parseInt(hex.slice(i, i + 2), 16));
  return new Uint8Array(arr);
}
