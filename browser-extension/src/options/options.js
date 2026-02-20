/**
 * SchichtID Extension — Options Page Script
 */
const ext = (typeof browser !== 'undefined') ? browser : chrome;

// ── Navigation ────────────────────────────────────────────────────────────────
document.querySelectorAll('.nav-item').forEach(item => {
  item.addEventListener('click', () => {
    document.querySelectorAll('.nav-item').forEach(n => n.classList.remove('active'));
    document.querySelectorAll('.page').forEach(p => p.classList.remove('active'));
    item.classList.add('active');
    document.getElementById(`page-${item.dataset.page}`).classList.add('active');
  });
});

// ── Helpers ───────────────────────────────────────────────────────────────────
function showAlert(id, show = true) {
  document.getElementById(id).style.display = show ? 'block' : 'none';
}
function hideAll(...ids) { ids.forEach(id => showAlert(id, false)); }
function msg(id, text, type = 'error') {
  const el = document.getElementById(id);
  el.textContent = text;
  el.style.display = 'block';
}

async function send(type, payload = {}) {
  return new Promise(resolve => ext.runtime.sendMessage({ type, ...payload }, resolve));
}

// ── Server settings ───────────────────────────────────────────────────────────
async function loadServerSettings() {
  const { schichtid_server_url } = await ext.storage.local.get('schichtid_server_url');
  if (schichtid_server_url) document.getElementById('server-url').value = schichtid_server_url;
}

document.getElementById('test-connection-btn').addEventListener('click', async () => {
  hideAll('server-ok', 'server-err');
  const url = document.getElementById('server-url').value.trim();
  try {
    const r = await fetch(`${url}/health`, { signal: AbortSignal.timeout(4000) });
    showAlert(r.ok ? 'server-ok' : 'server-err');
  } catch {
    showAlert('server-err');
  }
});

document.getElementById('save-server-btn').addEventListener('click', async () => {
  const url = document.getElementById('server-url').value.trim();
  await send('SET_SERVER_URL', { url });
  showAlert('server-ok');
  setTimeout(() => hideAll('server-ok'), 2000);
});

// ── Vault PIN ─────────────────────────────────────────────────────────────────
document.getElementById('save-pin-btn').addEventListener('click', async () => {
  hideAll('pin-ok', 'pin-err');
  const pin = document.getElementById('new-pin').value;
  const confirm = document.getElementById('confirm-pin').value;
  if (pin !== confirm || pin.length < 4) { showAlert('pin-err'); return; }
  await send('SET_PIN', { pin });
  showAlert('pin-ok');
  document.getElementById('new-pin').value = '';
  document.getElementById('confirm-pin').value = '';
  setTimeout(() => hideAll('pin-ok'), 2000);
});

document.getElementById('reset-vault-btn').addEventListener('click', async () => {
  if (!confirm('This will permanently delete all accounts and settings. Continue?')) return;
  await send('RESET_VAULT');
  window.close();
});

// ── TOTP Accounts ─────────────────────────────────────────────────────────────
let accounts = [];

async function loadAccounts() {
  const r = await send('GET_ACCOUNTS');
  accounts = r?.accounts || [];
  renderAccounts();
}

function renderAccounts() {
  const container = document.getElementById('accounts-list');
  if (accounts.length === 0) {
    container.innerHTML = '<div style="color:var(--muted);font-size:13px">No accounts yet.</div>';
    return;
  }
  container.innerHTML = accounts.map(acc => `
    <div class="account-row" data-id="${acc.id}">
      <div class="account-info">
        <strong>${esc(acc.issuer || acc.label)}</strong>
        <span>${esc(acc.issuer ? acc.label : '')} <span class="badge">${acc.period || 30}s · ${acc.digits || 6} digits</span></span>
      </div>
      <button class="btn btn-outline" style="padding:5px 10px;font-size:11px" onclick="copyUri('${acc.id}')">URI</button>
      <button class="btn btn-danger" style="padding:5px 10px;font-size:11px" onclick="deleteAccount('${acc.id}')">Delete</button>
    </div>
  `).join('');
}

window.deleteAccount = async (id) => {
  if (!confirm('Delete this account?')) return;
  await send('DELETE_ACCOUNT', { id });
  await loadAccounts();
};

window.copyUri = async (id) => {
  const acc = accounts.find(a => a.id === id);
  if (!acc) return;
  const label = acc.issuer ? `${acc.issuer}:${acc.label}` : acc.label;
  const uri = `otpauth://totp/${encodeURIComponent(label)}?secret=${acc.secret}&issuer=${encodeURIComponent(acc.issuer || '')}&period=${acc.period || 30}&digits=${acc.digits || 6}`;
  await navigator.clipboard.writeText(uri);
};

// Paste URI area
document.getElementById('paste-uri-area').addEventListener('click', () => {
  document.getElementById('add-account-manual').style.display = 'block';
});

// Try parsing pasted URI
document.addEventListener('paste', async (e) => {
  const text = e.clipboardData.getData('text').trim();
  if (!text.startsWith('otpauth://')) return;
  try {
    const url = new URL(text);
    const pathLabel = decodeURIComponent(url.pathname.slice(1));
    const secret = url.searchParams.get('secret') || '';
    const issuer = url.searchParams.get('issuer') || pathLabel.split(':')[0] || '';
    const label  = pathLabel.includes(':') ? pathLabel.split(':')[1].trim() : pathLabel;
    document.getElementById('acc-issuer').value  = issuer;
    document.getElementById('acc-label').value   = label;
    document.getElementById('acc-secret').value  = secret;
    document.getElementById('acc-period').value  = url.searchParams.get('period') || '30';
    document.getElementById('acc-digits').value  = url.searchParams.get('digits') || '6';
    document.getElementById('add-account-manual').style.display = 'block';
  } catch { /* not a valid URI */ }
});

document.getElementById('add-acc-btn').addEventListener('click', async () => {
  const issuer = document.getElementById('acc-issuer').value.trim();
  const label  = document.getElementById('acc-label').value.trim();
  const secret = document.getElementById('acc-secret').value.trim().toUpperCase().replace(/\s/g, '');
  const period = parseInt(document.getElementById('acc-period').value, 10) || 30;
  const digits = parseInt(document.getElementById('acc-digits').value, 10) || 6;
  hideAll('acc-err');
  if (!label || !secret) { msg('acc-err', 'Label and Secret are required'); return; }
  if (!/^[A-Z2-7]+=*$/.test(secret)) { msg('acc-err', 'Secret must be valid Base32'); return; }
  const id = crypto.randomUUID();
  await send('ADD_ACCOUNT', { account: { id, issuer, label, secret, period, digits, addedAt: Date.now() } });
  document.getElementById('add-account-manual').style.display = 'none';
  document.getElementById('acc-issuer').value = '';
  document.getElementById('acc-label').value = '';
  document.getElementById('acc-secret').value = '';
  await loadAccounts();
});

document.getElementById('cancel-acc-btn').addEventListener('click', () => {
  document.getElementById('add-account-manual').style.display = 'none';
});

// ── Import / Export ───────────────────────────────────────────────────────────
document.getElementById('export-btn').addEventListener('click', async () => {
  const r = await send('EXPORT_ACCOUNTS');
  if (!r?.data) return;
  const blob = new Blob([JSON.stringify(r.data, null, 2)], { type: 'application/json' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url; a.download = `schichtid-backup-${Date.now()}.json`; a.click();
  URL.revokeObjectURL(url);
});

document.getElementById('import-btn').addEventListener('click', async () => {
  const file = document.getElementById('import-file').files[0];
  if (!file) return;
  const text = await file.text();
  const data = JSON.parse(text);
  await send('IMPORT_ACCOUNTS', { data });
  await loadAccounts();
});

// ── Autofill settings ─────────────────────────────────────────────────────────
async function loadAutofillSettings() {
  const r = await ext.storage.local.get(['autofill_enabled', 'autosubmit_otp', 'show_badge', 'show_otp_badge']);
  document.getElementById('autofill-enabled').checked = r.autofill_enabled !== false;
  document.getElementById('autosubmit-otp').checked   = !!r.autosubmit_otp;
  document.getElementById('show-badge').checked        = r.show_badge !== false;
  document.getElementById('show-otp-badge').checked   = r.show_otp_badge !== false;
}

document.getElementById('save-autofill-btn').addEventListener('click', async () => {
  await ext.storage.local.set({
    autofill_enabled: document.getElementById('autofill-enabled').checked,
    autosubmit_otp:   document.getElementById('autosubmit-otp').checked,
    show_badge:       document.getElementById('show-badge').checked,
    show_otp_badge:   document.getElementById('show-otp-badge').checked,
  });
});

// ── Init ──────────────────────────────────────────────────────────────────────
function esc(s) { return String(s||'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c])); }

(async () => {
  await loadServerSettings();
  await loadAccounts();
  await loadAutofillSettings();
})();
