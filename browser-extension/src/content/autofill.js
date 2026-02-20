/**
 * SchichtID Extension — Content Script (autofill.js)
 *
 * Injected into every page. Detects:
 *  1. SchichtID-hosted login forms (email + OTP fields)
 *  2. Third-party pages using SchichtID as OIDC provider
 *     (detects "Sign in with SchichtID" buttons / iframes)
 *  3. TOTP/2FA code inputs on any site
 *
 * Injects a subtle overlay badge near detected fields + handles autofill.
 */

(function schichtidAutofill() {
  'use strict';

  const ext = (typeof browser !== 'undefined') ? browser : chrome;

  // ── Field selectors ──────────────────────────────────────────────────────────
  const EMAIL_SELECTORS  = ['input[type="email"]', 'input[name*="email"]', 'input[id*="email"]', 'input[autocomplete="email"]'];
  const OTP_SELECTORS    = ['input[autocomplete="one-time-code"]', 'input[name*="otp"]', 'input[name*="code"]', 'input[name*="totp"]', 'input[id*="otp"]', 'input[id*="code"]', 'input[maxlength="6"]', 'input[pattern="[0-9]{6}"]'];
  const SCHICHTID_MARK   = ['data-schichtid', 'data-sid', 'data-identity="schichtid"'];

  // ── State ────────────────────────────────────────────────────────────────────
  let sessionHint = null; // { email, name } from background

  // ── Detect if this is a SchichtID-hosted page ─────────────────────────────
  function isSchichtIDPage() {
    return !!document.querySelector('[data-schichtid], [data-sid-form]') ||
           document.title.includes('SchichtID') ||
           window.location.hostname.includes('schicht');
  }

  // ── Detect TOTP / OTP input fields ────────────────────────────────────────
  function findOtpFields() {
    const fields = [];
    for (const sel of OTP_SELECTORS) {
      document.querySelectorAll(sel).forEach(el => {
        if (!fields.includes(el) && el.type !== 'hidden') fields.push(el);
      });
    }
    return fields;
  }

  // ── Detect email fields ────────────────────────────────────────────────────
  function findEmailFields() {
    const fields = [];
    for (const sel of EMAIL_SELECTORS) {
      document.querySelectorAll(sel).forEach(el => {
        if (!fields.includes(el)) fields.push(el);
      });
    }
    return fields;
  }

  // ── Inject inline SchichtID badge next to a field ─────────────────────────
  function injectFieldBadge(input, onClick) {
    if (input.dataset.sidBadge) return; // already injected
    input.dataset.sidBadge = 'true';

    const badge = document.createElement('button');
    badge.type = 'button';
    badge.title = 'Fill with SchichtID';
    badge.style.cssText = `
      position: absolute;
      right: 6px;
      top: 50%;
      transform: translateY(-50%);
      width: 22px;
      height: 22px;
      background: #6366f1;
      border: none;
      border-radius: 4px;
      cursor: pointer;
      display: flex;
      align-items: center;
      justify-content: center;
      z-index: 999999;
      padding: 0;
      box-shadow: 0 1px 4px rgba(99,102,241,0.4);
    `;
    badge.innerHTML = `<svg width="14" height="14" viewBox="0 0 24 24" fill="white">
      <circle cx="12" cy="8" r="4"/><path d="M4 20c0-4 3.6-7 8-7s8 3 8 7"/>
    </svg>`;
    badge.addEventListener('click', (e) => { e.preventDefault(); e.stopPropagation(); onClick(input); });

    // Wrap input in relative-positioned container
    const wrapper = document.createElement('div');
    wrapper.style.cssText = 'position: relative; display: inline-block; width: 100%;';
    input.parentNode.insertBefore(wrapper, input);
    wrapper.appendChild(input);
    wrapper.appendChild(badge);
  }

  // ── Fill email field ───────────────────────────────────────────────────────
  async function fillEmail(input) {
    if (!sessionHint) {
      sessionHint = await new Promise(resolve =>
        ext.runtime.sendMessage({ type: 'GET_SESSION' }, r => resolve(r?.user))
      );
    }
    if (sessionHint?.email) {
      input.value = sessionHint.email;
      input.dispatchEvent(new Event('input', { bubbles: true }));
      input.dispatchEvent(new Event('change', { bubbles: true }));
    } else {
      ext.runtime.sendMessage({ type: 'OPEN_LOGIN_TAB' });
    }
  }

  // ── Fill OTP field ─────────────────────────────────────────────────────────
  async function fillOtp(input) {
    // Ask popup/background to provide the current TOTP code for this site
    const code = await new Promise(resolve =>
      ext.runtime.sendMessage({ type: 'GET_TOTP_FOR_SITE', host: location.hostname }, r => resolve(r?.code))
    );
    if (code) {
      input.value = code;
      input.dispatchEvent(new Event('input', { bubbles: true }));
      input.dispatchEvent(new Event('change', { bubbles: true }));
      // Auto-submit if it's 6 digits and a submit button exists nearby
      if (code.length === 6) {
        const form = input.closest('form');
        const submit = form?.querySelector('[type="submit"], button:not([type="button"])');
        if (submit) setTimeout(() => submit.click(), 300);
      }
    } else {
      showToast('No TOTP account found for this site. Add one in SchichtID Authenticator.');
    }
  }

  // ── Toast notification ─────────────────────────────────────────────────────
  function showToast(msg) {
    const toast = document.createElement('div');
    toast.style.cssText = `
      position: fixed; bottom: 20px; right: 20px; z-index: 9999999;
      background: #1a1a2e; color: #e2e8f0; padding: 12px 18px;
      border-radius: 8px; font-size: 14px; font-family: system-ui, sans-serif;
      box-shadow: 0 4px 20px rgba(0,0,0,0.4);
      border-left: 3px solid #6366f1;
      animation: sidSlideIn 0.25s ease;
      max-width: 320px; line-height: 1.4;
    `;
    toast.textContent = msg;

    const style = document.createElement('style');
    style.textContent = '@keyframes sidSlideIn { from { opacity:0; transform: translateX(40px) } to { opacity:1; transform: translateX(0) } }';
    document.head.appendChild(style);
    document.body.appendChild(toast);
    setTimeout(() => toast.remove(), 4000);
  }

  // ── Observe DOM for dynamic forms ──────────────────────────────────────────
  function scan() {
    const emailFields = findEmailFields();
    const otpFields   = findOtpFields();

    emailFields.forEach(f => injectFieldBadge(f, fillEmail));
    otpFields.forEach(f => injectFieldBadge(f, fillOtp));

    if ((emailFields.length > 0 || otpFields.length > 0) && isSchichtIDPage()) {
      ext.runtime.sendMessage({ type: 'CONTENT_FOUND_SCHICHTID_FORM' });
    }
  }

  // ── Message listener ───────────────────────────────────────────────────────
  ext.runtime.onMessage.addListener((msg) => {
    if (msg.type === 'SESSION_HINT') {
      sessionHint = msg;
    }
    if (msg.type === 'TRIGGER_AUTOFILL') {
      const emailField = findEmailFields()[0];
      if (emailField) fillEmail(emailField);
    }
    if (msg.type === 'FILL_OTP') {
      const otpField = findOtpFields()[0];
      if (otpField) fillOtp(otpField);
    }
  });

  // ── Run ────────────────────────────────────────────────────────────────────
  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', scan);
  } else {
    scan();
  }

  // Watch for dynamically added forms (SPAs)
  const observer = new MutationObserver(() => scan());
  observer.observe(document.body, { childList: true, subtree: true });

})();
