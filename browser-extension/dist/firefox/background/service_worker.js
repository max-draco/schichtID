/**
 * SchichtID Extension — Background Service Worker (Chrome/Edge MV3 + Firefox MV2)
 *
 * Responsibilities:
 *  - Badge icon management (green = logged in, grey = logged out, red = error)
 *  - Periodic session refresh (every 15 min)
 *  - Alarm-based TOTP countdown badge
 *  - Message routing between popup ↔ content scripts ↔ background
 *  - Context menu "Sign in with SchichtID" on any page
 */

// ── Compat shim (Firefox uses browser.*, Chrome uses chrome.*) ─────────────────
const ext = (typeof browser !== 'undefined') ? browser : chrome;

// ── Badge helpers ──────────────────────────────────────────────────────────────
function setLoggedIn()  { ext.action.setBadgeText({ text: '' });    ext.action.setIcon({ path: { 48: 'icons/icon48.png'    } }); }
function setLoggedOut() { ext.action.setBadgeText({ text: '' });    ext.action.setIcon({ path: { 48: 'icons/icon48_off.png' } }); }
function setError()     { ext.action.setBadgeText({ text: '!' });   ext.action.setBadgeBackgroundColor({ color: '#ef4444' }); }
function setBusy()      { ext.action.setBadgeText({ text: '...' }); ext.action.setBadgeBackgroundColor({ color: '#94a3b8' }); }

// ── Session state ─────────────────────────────────────────────────────────────
let sessionCheckInterval = null;
let currentUser = null;
let serverUrl   = 'http://localhost:18081';

async function loadServerUrl() {
  const { schichtid_server_url } = await ext.storage.local.get('schichtid_server_url');
  if (schichtid_server_url) serverUrl = schichtid_server_url;
}

async function checkSession() {
  await loadServerUrl();
  try {
    const res = await fetch(`${serverUrl}/v1/auth/me`, {
      credentials: 'include',
      signal: AbortSignal.timeout(5000)
    });
    if (res.ok) {
      currentUser = await res.json();
      ext.action.setBadgeText({ text: '' });
      ext.action.setBadgeBackgroundColor({ color: '#22c55e' });
      ext.action.setTitle({ title: `SchichtID — ${currentUser.email || 'Signed in'}` });
    } else {
      currentUser = null;
      setLoggedOut();
      ext.action.setTitle({ title: 'SchichtID — Sign in' });
    }
  } catch {
    currentUser = null;
    setError();
    ext.action.setTitle({ title: 'SchichtID — Server unreachable' });
  }
}

// ── Alarms ─────────────────────────────────────────────────────────────────────
ext.alarms.create('session-check', { periodInMinutes: 15 });
ext.alarms.create('badge-refresh', { periodInMinutes: 0.5 });

ext.alarms.onAlarm.addListener(async (alarm) => {
  if (alarm.name === 'session-check') await checkSession();
  if (alarm.name === 'badge-refresh')  await checkSession();
});

// ── Context menu ──────────────────────────────────────────────────────────────
ext.runtime.onInstalled.addListener(() => {
  ext.contextMenus.create({
    id: 'schichtid-signin',
    title: 'Sign in with SchichtID',
    contexts: ['page', 'frame'],
  });
  ext.contextMenus.create({
    id: 'schichtid-fill-otp',
    title: 'Fill SchichtID OTP code',
    contexts: ['editable'],
  });
  checkSession();
});

ext.contextMenus.onClicked.addListener((info, tab) => {
  if (info.menuItemId === 'schichtid-signin') {
    ext.tabs.sendMessage(tab.id, { type: 'TRIGGER_SIGNIN' });
  }
  if (info.menuItemId === 'schichtid-fill-otp') {
    ext.tabs.sendMessage(tab.id, { type: 'FILL_OTP' });
  }
});

// ── Keyboard commands ──────────────────────────────────────────────────────────
ext.commands.onCommand.addListener((command, tab) => {
  if (command === 'autofill' && tab) {
    ext.tabs.sendMessage(tab.id, { type: 'TRIGGER_AUTOFILL' });
  }
});

// ── Message bus ───────────────────────────────────────────────────────────────
ext.runtime.onMessage.addListener((msg, sender, sendResponse) => {
  switch (msg.type) {

    case 'GET_SESSION':
      sendResponse({ user: currentUser, serverUrl });
      return false;

    case 'SET_SERVER_URL':
      serverUrl = msg.url;
      ext.storage.local.set({ schichtid_server_url: msg.url });
      checkSession().then(() => sendResponse({ ok: true }));
      return true; // async

    case 'LOGOUT':
      (async () => {
        try {
          await fetch(`${serverUrl}/v1/auth/logout`, { method: 'POST', credentials: 'include' });
        } finally {
          currentUser = null;
          setLoggedOut();
          sendResponse({ ok: true });
        }
      })();
      return true;

    case 'CHECK_SESSION':
      checkSession().then(() => sendResponse({ user: currentUser }));
      return true;

    case 'OPEN_LOGIN_TAB':
      ext.tabs.create({ url: `${serverUrl.replace(':18081', ':18088')}/login` });
      sendResponse({ ok: true });
      return false;

    case 'CONTENT_FOUND_SCHICHTID_FORM':
      // Content script detected a SchichtID login form — pre-fetch OTP if logged in
      if (currentUser) {
        ext.tabs.sendMessage(sender.tab.id, {
          type: 'SESSION_HINT',
          email: currentUser.email,
          name: currentUser.display_name,
        });
      }
      sendResponse({ ok: true });
      return false;

    case 'NOTIFY':
      ext.notifications.create({
        type: 'basic',
        iconUrl: 'icons/icon48.png',
        title: msg.title || 'SchichtID',
        message: msg.message || '',
      });
      sendResponse({ ok: true });
      return false;

    default:
      sendResponse({ error: 'unknown message type' });
      return false;
  }
});

// ── Initial check on service worker startup ────────────────────────────────────
checkSession();
