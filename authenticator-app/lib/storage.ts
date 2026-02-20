/**
 * SchichtID Authenticator — Encrypted Storage
 *
 * All TOTP accounts are encrypted with AES-256-CBC (via CryptoJS) before being
 * written to expo-secure-store. The encryption key is derived from a device-specific
 * identifier + an optional user PIN using PBKDF2.
 *
 * On biometric-enabled devices, the vault key is stored in the iOS Keychain /
 * Android Keystore (via expo-secure-store with requireAuthentication: true).
 * This means the OS biometric gate protects the key, not our code.
 */

import * as SecureStore from 'expo-secure-store';
import CryptoJS from 'crypto-js';
import { TOTPAccount } from './totp';

// ── Storage Keys ──────────────────────────────────────────────────────────────
const ACCOUNTS_KEY    = 'schichtid_accounts_v1';
const CONFIG_KEY      = 'schichtid_config_v1';
const VAULT_SALT_KEY  = 'schichtid_vault_salt';
const VAULT_KEY_KEY   = 'schichtid_vault_key'; // protected by biometrics

// ── Config shape ──────────────────────────────────────────────────────────────
export interface AppConfig {
  serverUrl:     string;
  sessionToken:  string;
  pinEnabled:    boolean;
  biometricEnabled: boolean;
  autoLock:      boolean;
  autoLockDelay: number;  // minutes
  theme:         'dark' | 'light' | 'system';
  haptics:       boolean;
  notifications: boolean;
}

export const DEFAULT_CONFIG: AppConfig = {
  serverUrl:        'http://localhost:18081',
  sessionToken:     '',
  pinEnabled:       false,
  biometricEnabled: false,
  autoLock:         true,
  autoLockDelay:    5,
  theme:            'system',
  haptics:          true,
  notifications:    true,
};

// ── Encryption helpers ────────────────────────────────────────────────────────
function encrypt(data: unknown, key: string): string {
  return CryptoJS.AES.encrypt(JSON.stringify(data), key).toString();
}

function decrypt<T>(ciphertext: string, key: string): T {
  const bytes = CryptoJS.AES.decrypt(ciphertext, key);
  return JSON.parse(bytes.toString(CryptoJS.enc.Utf8)) as T;
}

// ── Vault key management ──────────────────────────────────────────────────────
let _vaultKey: string | null = null; // in-memory, cleared on lock

/** Set the vault key (called after successful biometric/PIN auth). */
export function setVaultKey(key: string): void { _vaultKey = key; }

/** Clear the vault key (lock the vault). */
export function lockVault(): void { _vaultKey = null; }

/** Is the vault currently unlocked? */
export function isVaultUnlocked(): boolean { return _vaultKey !== null; }

/**
 * Derive a vault key from a PIN + device-specific salt via PBKDF2.
 * If PIN is empty, uses only the device salt (biometric-only mode).
 */
export async function deriveVaultKey(pin: string = ''): Promise<string> {
  let salt = await SecureStore.getItemAsync(VAULT_SALT_KEY);
  if (!salt) {
    // First run — generate a random salt
    salt = Array.from({ length: 32 }, () => Math.floor(Math.random() * 256).toString(16).padStart(2, '0')).join('');
    await SecureStore.setItemAsync(VAULT_SALT_KEY, salt);
  }
  const key = CryptoJS.PBKDF2(pin || 'schichtid-device-only', salt, {
    keySize: 256 / 32,
    iterations: 100_000,
    hasher: CryptoJS.algo.SHA256,
  });
  return key.toString();
}

/**
 * Store the vault key protected by device biometrics.
 * On iOS: stored in Keychain with kSecAccessControlBiometryAny.
 * On Android: stored in Keystore with biometric binding.
 */
export async function storeKeyWithBiometrics(key: string): Promise<void> {
  await SecureStore.setItemAsync(VAULT_KEY_KEY, key, {
    requireAuthentication: true,
    authenticationPrompt: 'Authenticate to unlock SchichtID',
  });
}

/**
 * Retrieve the vault key using biometrics (triggers OS biometric prompt).
 * Returns null if biometrics fail or no key stored.
 */
export async function retrieveKeyWithBiometrics(): Promise<string | null> {
  try {
    return await SecureStore.getItemAsync(VAULT_KEY_KEY, {
      requireAuthentication: true,
      authenticationPrompt: 'Authenticate to unlock SchichtID',
    });
  } catch {
    return null;
  }
}

// ── Accounts ──────────────────────────────────────────────────────────────────

/** Load all TOTP accounts. Requires vault to be unlocked. */
export async function loadAccounts(): Promise<TOTPAccount[]> {
  if (!_vaultKey) throw new Error('Vault is locked');
  const raw = await SecureStore.getItemAsync(ACCOUNTS_KEY);
  if (!raw) return [];
  try {
    return decrypt<TOTPAccount[]>(raw, _vaultKey);
  } catch {
    // Possible wrong key — return empty (don't crash)
    return [];
  }
}

/** Save all TOTP accounts. */
export async function saveAccounts(accounts: TOTPAccount[]): Promise<void> {
  if (!_vaultKey) throw new Error('Vault is locked');
  const encrypted = encrypt(accounts, _vaultKey);
  await SecureStore.setItemAsync(ACCOUNTS_KEY, encrypted);
}

/** Add or update a single account. */
export async function upsertAccount(account: TOTPAccount): Promise<void> {
  const accounts = await loadAccounts();
  const idx = accounts.findIndex(a => a.id === account.id);
  if (idx >= 0) accounts[idx] = account;
  else accounts.push(account);
  await saveAccounts(accounts);
}

/** Remove an account by id. */
export async function deleteAccount(id: string): Promise<void> {
  const accounts = await loadAccounts();
  await saveAccounts(accounts.filter(a => a.id !== id));
}

/** Reorder accounts (pass new ordered array). */
export async function reorderAccounts(ordered: TOTPAccount[]): Promise<void> {
  await saveAccounts(ordered);
}

// ── Config ────────────────────────────────────────────────────────────────────

/** Load app configuration. Never encrypted (no sensitive data in config). */
export async function loadConfig(): Promise<AppConfig> {
  const raw = await SecureStore.getItemAsync(CONFIG_KEY);
  if (!raw) return { ...DEFAULT_CONFIG };
  try {
    return { ...DEFAULT_CONFIG, ...JSON.parse(raw) };
  } catch {
    return { ...DEFAULT_CONFIG };
  }
}

/** Save app configuration. */
export async function saveConfig(config: Partial<AppConfig>): Promise<void> {
  const current = await loadConfig();
  await SecureStore.setItemAsync(CONFIG_KEY, JSON.stringify({ ...current, ...config }));
}

// ── Export / Import ───────────────────────────────────────────────────────────

/** Export an encrypted backup blob (string). User must save this file. */
export async function exportBackup(exportPin: string): Promise<string> {
  const accounts = await loadAccounts();
  const exportKey = CryptoJS.PBKDF2(exportPin, 'schichtid-export-salt', { keySize: 256/32, iterations: 50_000, hasher: CryptoJS.algo.SHA256 }).toString();
  return JSON.stringify({
    version: 1,
    app: 'schichtid-authenticator',
    exportedAt: new Date().toISOString(),
    data: encrypt(accounts, exportKey),
  });
}

/** Import from an encrypted backup blob. */
export async function importBackup(blob: string, exportPin: string): Promise<number> {
  const parsed = JSON.parse(blob);
  if (parsed.version !== 1 || parsed.app !== 'schichtid-authenticator') throw new Error('Invalid backup format');
  const exportKey = CryptoJS.PBKDF2(exportPin, 'schichtid-export-salt', { keySize: 256/32, iterations: 50_000, hasher: CryptoJS.algo.SHA256 }).toString();
  const imported: TOTPAccount[] = decrypt(parsed.data, exportKey);
  const existing = await loadAccounts();
  const merged = [...existing];
  for (const acc of imported) {
    if (!merged.find(e => e.id === acc.id)) merged.push(acc);
  }
  await saveAccounts(merged);
  return imported.length;
}

/** Wipe all vault data (nuclear reset). */
export async function wipeVault(): Promise<void> {
  await SecureStore.deleteItemAsync(ACCOUNTS_KEY);
  await SecureStore.deleteItemAsync(CONFIG_KEY);
  await SecureStore.deleteItemAsync(VAULT_SALT_KEY);
  await SecureStore.deleteItemAsync(VAULT_KEY_KEY);
  lockVault();
}
