/**
 * SchichtID Authenticator — API Client (React Native)
 * Connects to auth_service, identity_service, etc.
 */

import { loadConfig } from './storage';

// ── Types ─────────────────────────────────────────────────────────────────────

export interface OtpChallengeResponse {
  challenge_id: string;
  expires_in: number;
}

export interface AuthResponse {
  token: string;
  user_id: string;
  session_id: string;
}

export interface UserProfile {
  user_id: string;
  email: string;
  display_name: string;
  avatar_url: string;
  locale: string;
  phone_number?: string;
  phone_verified?: boolean;
}

export interface EnabledProviders {
  providers: string[];
}

// ── HTTP helpers ──────────────────────────────────────────────────────────────

async function getBaseUrl(): Promise<string> {
  const config = await loadConfig();
  return config.serverUrl.replace(/\/$/, '');
}

async function request<T>(
  method: string,
  path: string,
  body?: unknown,
  extraHeaders?: Record<string, string>,
  baseUrlOverride?: string,
): Promise<T> {
  const base = baseUrlOverride || (await getBaseUrl());
  const url  = `${base}${path}`;
  const headers: Record<string, string> = {
    'Content-Type': 'application/json',
    ...extraHeaders,
  };

  const opts: RequestInit = { method, headers };
  if (body) opts.body = JSON.stringify(body);

  const res = await fetch(url, opts);
  const text = await res.text();
  let data: any;
  try { data = JSON.parse(text); } catch { data = { raw: text }; }

  if (!res.ok) {
    const err = new Error(data.error || data.message || `HTTP ${res.status}`) as any;
    err.status = res.status;
    err.data   = data;
    throw err;
  }
  return data as T;
}

// ── Auth ──────────────────────────────────────────────────────────────────────

/** Send an OTP challenge to an email address. */
export async function sendEmailOtp(email: string): Promise<OtpChallengeResponse> {
  return request('POST', '/v1/auth/challenge', { email });
}

/** Verify an email OTP. */
export async function verifyEmailOtp(challengeId: string, otp: string): Promise<AuthResponse> {
  return request('POST', '/v1/auth/verify', { challenge_id: challengeId, otp });
}

/** Send an OTP to a WhatsApp number. */
export async function sendWhatsappOtp(phone: string): Promise<OtpChallengeResponse> {
  return request('POST', '/v1/auth/whatsapp/challenge', { phone });
}

/** Verify a WhatsApp OTP. */
export async function verifyWhatsappOtp(challengeId: string, otp: string): Promise<AuthResponse> {
  return request('POST', '/v1/auth/whatsapp/verify', { challenge_id: challengeId, otp });
}

/** Check if a session token is still valid. Returns user profile or null. */
export async function getSessionInfo(sessionToken: string): Promise<UserProfile | null> {
  try {
    return await request<UserProfile>('GET', '/v1/auth/me', undefined, {
      Authorization: `Bearer ${sessionToken}`,
    });
  } catch (e: any) {
    if (e.status === 401) return null;
    throw e;
  }
}

/** Refresh a session. */
export async function refreshSession(sessionToken: string): Promise<AuthResponse> {
  return request('POST', '/v1/auth/refresh', undefined, {
    Authorization: `Bearer ${sessionToken}`,
  });
}

/** Log out. */
export async function logout(sessionToken: string): Promise<void> {
  await request('POST', '/v1/auth/logout', undefined, {
    Authorization: `Bearer ${sessionToken}`,
  });
}

// ── Social providers ──────────────────────────────────────────────────────────

/** Get list of enabled social providers from the server. */
export async function getEnabledProviders(): Promise<string[]> {
  try {
    const res = await request<EnabledProviders>('GET', '/v1/auth/social/providers');
    return res.providers || [];
  } catch {
    return [];
  }
}

// ── Identity ──────────────────────────────────────────────────────────────────

/** Get user profile from identity_service. */
export async function getProfile(sessionToken: string): Promise<UserProfile | null> {
  const base = await getBaseUrl();
  const identityBase = base.replace(/:\d+$/, ':18082');
  try {
    return await request<UserProfile>('GET', '/v1/identity/me', undefined, {
      Authorization: `Bearer ${sessionToken}`,
    }, identityBase);
  } catch {
    return null;
  }
}

// ── TOTP (server-side) ────────────────────────────────────────────────────────

/** Enroll TOTP for the current user (server-managed, not offline). */
export async function enrollTotp(sessionToken: string): Promise<{ secret: string; qr_uri: string; backup_codes: string[] }> {
  const base = await getBaseUrl();
  const totpBase = base.replace(/:\d+$/, ':18083');
  return request('POST', '/v1/totp/enroll', undefined, { Authorization: `Bearer ${sessionToken}` }, totpBase);
}

/** Verify a TOTP code server-side. */
export async function verifyTotpCode(code: string, sessionToken: string): Promise<{ valid: boolean }> {
  const base = await getBaseUrl();
  const totpBase = base.replace(/:\d+$/, ':18083');
  return request('POST', '/v1/totp/verify', { code }, { Authorization: `Bearer ${sessionToken}` }, totpBase);
}

// ── Health check ──────────────────────────────────────────────────────────────

export async function healthCheck(): Promise<{ ok: boolean; service?: string; latencyMs?: number }> {
  const base = await getBaseUrl();
  const start = Date.now();
  try {
    const res = await fetch(`${base}/health`, { signal: AbortSignal.timeout(5000) });
    const latencyMs = Date.now() - start;
    if (!res.ok) return { ok: false, latencyMs };
    const data = await res.json();
    return { ok: true, service: data.service, latencyMs };
  } catch {
    return { ok: false };
  }
}
