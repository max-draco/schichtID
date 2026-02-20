/**
 * SchichtID Extension — API Client
 * Handles communication with the SchichtID server (auth_service, login_service).
 */

let _serverUrl = 'http://localhost:18081';
let _sessionToken = '';

export function configure(serverUrl, sessionToken = '') {
  _serverUrl = serverUrl.replace(/\/$/, '');
  _sessionToken = sessionToken;
}

async function request(method, path, body = null, extraHeaders = {}) {
  const url = `${_serverUrl}${path}`;
  const headers = { 'Content-Type': 'application/json', ...extraHeaders };
  if (_sessionToken) headers['Cookie'] = `schichtid_session=${_sessionToken}`;

  const opts = { method, headers, credentials: 'include' };
  if (body) opts.body = JSON.stringify(body);

  const res = await fetch(url, opts);
  const text = await res.text();
  let data;
  try { data = JSON.parse(text); } catch { data = { raw: text }; }

  if (!res.ok) throw Object.assign(new Error(data.error || data.message || `HTTP ${res.status}`), { status: res.status, data });
  return data;
}

// ── Health ────────────────────────────────────────────────────────────────────
export async function healthCheck(serverUrl) {
  const base = (serverUrl || _serverUrl).replace(/\/$/, '');
  const res = await fetch(`${base}/health`, { signal: AbortSignal.timeout(4000) });
  return res.ok ? res.json() : null;
}

// ── Auth flows ────────────────────────────────────────────────────────────────

/** Send OTP challenge (email or phone). */
export async function sendOtpChallenge(email) {
  return request('POST', '/v1/auth/challenge', { email });
}

/** Verify OTP. Returns { token, user_id, session_id }. */
export async function verifyOtp(challengeId, otp) {
  return request('POST', '/v1/auth/verify', { challenge_id: challengeId, otp });
}

/** Send WhatsApp OTP. */
export async function sendWhatsappOtp(phone) {
  return request('POST', '/v1/auth/whatsapp/challenge', { phone });
}

/** Verify WhatsApp OTP. */
export async function verifyWhatsappOtp(challengeId, otp) {
  return request('POST', '/v1/auth/whatsapp/verify', { challenge_id: challengeId, otp });
}

/** Refresh current session. */
export async function refreshSession() {
  return request('POST', '/v1/auth/refresh');
}

/** Logout. */
export async function logout() {
  return request('POST', '/v1/auth/logout');
}

// ── Session info ──────────────────────────────────────────────────────────────

/** Check if the current session is still valid. Returns user info or null. */
export async function getSessionInfo() {
  try {
    return await request('GET', '/v1/auth/me');
  } catch (e) {
    if (e.status === 401) return null;
    throw e;
  }
}

// ── Social providers ──────────────────────────────────────────────────────────

/** Get list of enabled social providers. */
export async function getEnabledProviders() {
  try {
    const data = await request('GET', '/v1/auth/social/providers');
    return data.providers || [];
  } catch {
    return [];
  }
}

/** Get the social login URL for a provider (redirect user there). */
export function getSocialLoginUrl(provider, redirectUri) {
  const base = _serverUrl.replace(':18081', ':18088'); // login service
  return `${base}/login/social/${provider}?redirect_uri=${encodeURIComponent(redirectUri || '')}`;
}

// ── TOTP (server-side verification only — local generation is in totp.js) ─────

/** Verify a TOTP code server-side for the current user. */
export async function verifyTotpCode(code) {
  return request('POST', '/v1/totp/verify', { code });
}

// ── Identity ──────────────────────────────────────────────────────────────────

/** Get current user profile. */
export async function getProfile() {
  const identityUrl = _serverUrl.replace(':18081', ':18082');
  const res = await fetch(`${identityUrl}/v1/identity/me`, {
    headers: { Cookie: `schichtid_session=${_sessionToken}` },
    credentials: 'include'
  });
  if (!res.ok) return null;
  return res.json();
}

// ── OAuth consent (forwarded to oauth_service) ────────────────────────────────
export async function getConsentChallenge(consentChallenge) {
  const oauthUrl = _serverUrl.replace(':18081', ':18084');
  const res = await fetch(`${oauthUrl}/oauth/consent?consent_challenge=${consentChallenge}`, { credentials: 'include' });
  if (!res.ok) return null;
  return res.json();
}
