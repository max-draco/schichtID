/**
 * SchichtID Extension — Popup Script
 * Manages UI for the three-tab popup: Codes | Session | Quick OTP
 */

// ── Compat shim ───────────────────────────────────────────────────────────────
const ext = (typeof browser !== 'undefined') ? browser : chrome;

// ── Dynamic imports (works in popup context) ───────────────────────────────────
// We inline the essential TOTP + storage functions here since popup pages
// cannot use ES module top-level imports in all browser configurations.

// ── Base32 decode (inline copy for popup) ────────────────────────────────────
const B32 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ234567';
function b32decode(s) {
  s = s.toUpperCase().replace(/=+$/, '').replace(/\s/g, '');
  let bits = 0, n = 0; const out = [];
  for (const c of s) { const v = B32.indexOf(c); if (v < 0) continue; bits = (bits << 5) | v; n += 5; if (n >= 8) { n -= 8; out.push((bits >> n) & 0xff); } }
  return new Uint8Array(out);
}
async function getTOTP(secret, period = 30, digits = 6) {
  const epoch = Math.floor(Date.now() / 1000);
  const counter = Math.floor(epoch / period);
  const remaining = period - (epoch % period);
  const progress = remaining / period;
  const counterBuf = new Uint8Array(8);
  let c = counter;
  for (let i = 7; i >= 0; i--) { counterBuf[i] = c & 0xff; c = Math.floor(c / 256); }
  const key = await crypto.subtle.importKey('raw', b32decode(secret), { name: 'HMAC', hash: 'SHA-1' }, false, ['sign']);
  const sig = new Uint8Array(await crypto.subtle.sign('HMAC', key, counterBuf));
  const off = sig[sig.length - 1] & 0x0f;
  const code = String(((sig[off]&0x7f)<<24|(sig[off+1]&0xff)<<16|(sig[off+2]&0xff)<<8|(sig[off+3]&0xff)) % (10**digits)).padStart(digits, '0');
  return { code, remaining, progress };
}

// ── Storage helpers (via chrome.storage.local, no encryption in popup context for demo) ──
// For production, the popup communicates with the background for vault ops.
async function getStoredAccounts() {
  return new Promise(resolve =>
    ext.runtime.sendMessage({ type: 'GET_ACCOUNTS' }, r => resolve(r?.accounts || []))
  );
}
async function getSessionFromBg() {
  return new Promise(resolve =>
    ext.runtime.sendMessage({ type: 'GET_SESSION' }, r => resolve(r || {}))
  );
}

// ── DOM refs ──────────────────────────────────────────────────────────────────
const statusDot   = document.getElementById('status-dot');
const statusLabel = document.getElementById('status-label');
const accountList = document.getElementById('account-list');
const emptyCodes  = document.getElementById('empty-codes');
const sessionContent = document.getElementById('session-content');
const lockedOverlay  = document.getElementById('locked-overlay');

// ── Tab switching ─────────────────────────────────────────────────────────────
document.querySelectorAll('.tab').forEach(tab => {
  tab.addEventListener('click', () => {
    document.querySelectorAll('.tab').forEach(t => t.classList.remove('active'));
    document.querySelectorAll('.panel').forEach(p => p.classList.remove('active'));
    tab.classList.add('active');
    document.getElementById(`panel-${tab.dataset.tab}`).classList.add('active');
  });
});

// ── Countdown ring ────────────────────────────────────────────────────────────
const CIRC = 2 * Math.PI * 12; // r=12, circumference ≈ 75.4

function buildAccountCard(account) {
  const card = document.createElement('div');
  card.className = 'account-card';
  card.dataset.id = account.id;
  card.innerHTML = `
    <div class="account-meta">
      <span class="account-issuer">${esc(account.issuer || account.label)}</span>
      <span class="account-label">${account.issuer ? esc(account.label) : ''}</span>
    </div>
    <div class="code-row">
      <span class="code" id="code-${account.id}">••• •••</span>
      <div class="ring-wrap" id="ring-${account.id}">
        <svg width="32" height="32" viewBox="0 0 32 32">
          <circle class="ring-bg"  cx="16" cy="16" r="12"/>
          <circle class="ring-arc" cx="16" cy="16" r="12"
            stroke-dasharray="${CIRC}" stroke-dashoffset="0" id="arc-${account.id}"/>
        </svg>
        <span class="ring-label" id="rlabel-${account.id}">30</span>
      </div>
      <button class="copy-btn" id="copy-${account.id}">Copy</button>
    </div>
  `;
  card.querySelector(`#copy-${account.id}`).addEventListener('click', () => copyCode(account.id));
  return card;
}

let accounts = [];
let tickHandle = null;

async function loadCodes() {
  accounts = await getStoredAccounts();
  accountList.innerHTML = '';
  if (accounts.length === 0) {
    emptyCodes.style.display = 'block';
    return;
  }
  emptyCodes.style.display = 'none';
  for (const acc of accounts) {
    accountList.appendChild(buildAccountCard(acc));
  }
  await tick();
  if (tickHandle) clearInterval(tickHandle);
  tickHandle = setInterval(tick, 1000);
}

async function tick() {
  for (const acc of accounts) {
    try {
      const { code, remaining, progress } = await getTOTP(acc.secret, acc.period || 30, acc.digits || 6);
      const codeEl   = document.getElementById(`code-${acc.id}`);
      const arcEl    = document.getElementById(`arc-${acc.id}`);
      const rlabelEl = document.getElementById(`rlabel-${acc.id}`);
      const ringEl   = document.getElementById(`ring-${acc.id}`);
      if (!codeEl) continue;

      // Format code: "123 456"
      codeEl.textContent = code.slice(0, 3) + ' ' + code.slice(3);
      codeEl.className = 'code' + (remaining <= 5 ? ' critical' : remaining <= 10 ? ' expiring' : '');
      ringEl.className = 'ring-wrap' + (remaining <= 5 ? ' critical' : remaining <= 10 ? ' expiring' : '');

      const offset = CIRC * (1 - progress);
      arcEl.style.strokeDashoffset = offset;
      rlabelEl.textContent = remaining;
    } catch { /* invalid secret — skip */ }
  }
}

async function copyCode(id) {
  const acc = accounts.find(a => a.id === id);
  if (!acc) return;
  const { code } = await getTOTP(acc.secret, acc.period || 30, acc.digits || 6);
  await navigator.clipboard.writeText(code);
  const btn = document.getElementById(`copy-${id}`);
  btn.textContent = 'Copied!';
  btn.classList.add('copied');
  setTimeout(() => { btn.textContent = 'Copy'; btn.classList.remove('copied'); }, 1500);
}

// ── Session panel ─────────────────────────────────────────────────────────────
async function loadSession() {
  const { user, serverUrl } = await getSessionFromBg();
  if (user) {
    const initial = (user.display_name || user.email || '?').charAt(0).toUpperCase();
    sessionContent.innerHTML = `
      <div class="user-card">
        <div class="user-avatar">${esc(initial)}</div>
        <div class="user-name">${esc(user.display_name || 'Unknown')}</div>
        <div class="user-email">${esc(user.email || '')}</div>
        <button class="btn btn-outline" id="view-dashboard-btn">Open Dashboard</button>
        <button class="btn btn-outline" id="refresh-session-btn" style="margin-top:7px">Refresh Session</button>
        <hr class="divider">
        <button class="btn btn-danger" id="logout-btn">Sign Out</button>
      </div>
      <p style="color:var(--muted);font-size:11px;margin-top:10px;text-align:center">
        Connected to <code style="color:var(--primary2)">${esc(serverUrl || 'localhost')}</code>
      </p>
    `;
    document.getElementById('logout-btn').addEventListener('click', doLogout);
    document.getElementById('refresh-session-btn').addEventListener('click', () =>
      ext.runtime.sendMessage({ type: 'CHECK_SESSION' }, () => loadSession()));
    document.getElementById('view-dashboard-btn').addEventListener('click', () =>
      ext.tabs.create({ url: (serverUrl || '').replace(':18081', ':18088') + '/login' }));
  } else {
    sessionContent.innerHTML = `
      <div class="signin-screen">
        <svg width="40" height="40" viewBox="0 0 24 24" fill="none" stroke="#6366f1" stroke-width="1.5" style="margin-bottom:12px">
          <path d="M15 3h6v18h-6M10 17l5-5-5-5M3 12h12"/>
        </svg>
        <h3>Not signed in</h3>
        <p>Sign in to SchichtID to manage sessions and enable autofill.</p>
        <button class="btn btn-primary" id="open-login-btn" style="margin-top:0">Sign In</button>
      </div>
    `;
    document.getElementById('open-login-btn').addEventListener('click', () =>
      ext.runtime.sendMessage({ type: 'OPEN_LOGIN_TAB' }));
  }
}

async function doLogout() {
  ext.runtime.sendMessage({ type: 'LOGOUT' }, () => loadSession());
}

// ── Status badge ──────────────────────────────────────────────────────────────
async function updateStatus() {
  const { user, serverUrl } = await getSessionFromBg();
  if (user) {
    statusDot.className = 'status-dot online';
    statusLabel.textContent = user.email || 'Online';
  } else {
    // Try a direct health check
    try {
      const base = (serverUrl || 'http://localhost:18081').replace(':18081', '');
      const r = await fetch(`${base}:18081/health`, { signal: AbortSignal.timeout(2000) });
      statusDot.className = r.ok ? 'status-dot' : 'status-dot offline';
      statusLabel.textContent = r.ok ? 'Server OK' : 'Server error';
    } catch {
      statusDot.className = 'status-dot offline';
      statusLabel.textContent = 'Unreachable';
    }
  }
}

// ── Quick OTP panel ───────────────────────────────────────────────────────────
let quickChallengeId = null;

document.getElementById('quick-send-btn').addEventListener('click', async () => {
  const recipient = document.getElementById('quick-recipient').value.trim();
  if (!recipient) return;
  const msgEl = document.getElementById('quick-msg');
  msgEl.textContent = 'Sending…';
  msgEl.style.color = 'var(--muted)';
  try {
    const { user, serverUrl } = await getSessionFromBg();
    const base = serverUrl || 'http://localhost:18081';
    const isPhone = recipient.startsWith('+');
    const endpoint = isPhone ? '/v1/auth/whatsapp/challenge' : '/v1/auth/challenge';
    const body = isPhone ? { phone: recipient } : { email: recipient };
    const res = await fetch(`${base}${endpoint}`, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) });
    const data = await res.json();
    if (data.challenge_id) {
      quickChallengeId = data.challenge_id;
      document.getElementById('quick-otp-verify').style.display = 'block';
      msgEl.textContent = `Code sent! Valid for ${data.expires_in || 300}s.`;
      msgEl.style.color = 'var(--success)';
    } else {
      msgEl.textContent = data.error || 'Failed to send code.';
      msgEl.style.color = 'var(--danger)';
    }
  } catch (e) {
    document.getElementById('quick-msg').textContent = e.message;
    document.getElementById('quick-msg').style.color = 'var(--danger)';
  }
});

document.getElementById('quick-verify-btn').addEventListener('click', async () => {
  if (!quickChallengeId) return;
  const code = document.getElementById('quick-otp-code').value.trim();
  const msgEl = document.getElementById('quick-msg');
  const { serverUrl } = await getSessionFromBg();
  const base = serverUrl || 'http://localhost:18081';
  const recipient = document.getElementById('quick-recipient').value.trim();
  const isPhone = recipient.startsWith('+');
  const endpoint = isPhone ? '/v1/auth/whatsapp/verify' : '/v1/auth/verify';
  try {
    const res = await fetch(`${base}${endpoint}`, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ challenge_id: quickChallengeId, otp: code }), credentials: 'include' });
    const data = await res.json();
    if (data.token) {
      msgEl.textContent = 'Signed in successfully!';
      msgEl.style.color = 'var(--success)';
      ext.runtime.sendMessage({ type: 'CHECK_SESSION' });
      setTimeout(() => updateStatus(), 500);
    } else {
      msgEl.textContent = data.error || 'Invalid code.';
      msgEl.style.color = 'var(--danger)';
    }
  } catch (e) {
    msgEl.textContent = e.message;
    msgEl.style.color = 'var(--danger)';
  }
});

// ── Unlock flow ───────────────────────────────────────────────────────────────
// For simplicity in this build: vault PIN is managed by the background.
// On first run, just show an empty vault (no PIN required unless user sets one in options).
async function checkVault() {
  const status = await new Promise(resolve =>
    ext.runtime.sendMessage({ type: 'VAULT_STATUS' }, r => resolve(r?.status || 'unlocked'))
  );
  if (status === 'locked') {
    lockedOverlay.style.display = 'block';
    const pinInput = document.getElementById('pin-input');
    document.getElementById('unlock-btn').addEventListener('click', async () => {
      const pin = pinInput.value;
      const ok = await new Promise(resolve =>
        ext.runtime.sendMessage({ type: 'UNLOCK_VAULT', pin }, r => resolve(r?.ok))
      );
      if (ok) {
        lockedOverlay.style.display = 'none';
        loadCodes();
      } else {
        document.getElementById('pin-error').textContent = 'Incorrect PIN';
      }
    });
    pinInput.addEventListener('keydown', e => { if (e.key === 'Enter') document.getElementById('unlock-btn').click(); });
  }
}

// ── Init ──────────────────────────────────────────────────────────────────────
function esc(str) {
  return String(str || '').replace(/[&<>"']/g, c => ({ '&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;' }[c]));
}

(async () => {
  await updateStatus();
  await loadCodes();
  await loadSession();
  await checkVault();
})();
