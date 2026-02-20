#pragma once
// pages.h — Embedded HTML/CSS for all SchichtID login UI pages.
// All pages are single-file, self-contained (no external CDN/assets).
// Branding injected at runtime from LoginConfig.

#include <string>
#include <vector>
#include "../login/config.h"

namespace schichtid {
namespace pages {

// Replace {{KEY}} placeholders in template string
static std::string render(std::string tmpl,
                           const std::vector<std::pair<std::string,std::string>>& vars) {
    for (auto& kv : vars) {
        std::string tag = "{{" + kv.first + "}}";
        size_t pos = 0;
        while ((pos = tmpl.find(tag, pos)) != std::string::npos) {
            tmpl.replace(pos, tag.size(), kv.second);
            pos += kv.second.size();
        }
    }
    return tmpl;
}

// ─────────────────────────────────────────────────────────────────────────────
// Shared CSS (injected into every page)
// ─────────────────────────────────────────────────────────────────────────────
static const std::string CSS = R"CSS(
*,*::before,*::after{box-sizing:border-box;margin:0;padding:0}
:root{
  --primary:{{PRIMARY_COLOR}};
  --accent:{{ACCENT_COLOR}};
  --bg:#0f0f13;
  --surface:#1a1a24;
  --surface2:#22222e;
  --border:#2e2e3e;
  --text:#f0f0f8;
  --text2:#9898b0;
  --text3:#606080;
  --radius:12px;
  --shadow:0 4px 24px rgba(0,0,0,.5);
  --transition:200ms ease;
}
body{
  font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,Helvetica,Arial,sans-serif;
  background:var(--bg);
  color:var(--text);
  min-height:100vh;
  display:grid;
  place-items:center;
  padding:16px;
}
.card{
  background:var(--surface);
  border:1px solid var(--border);
  border-radius:var(--radius);
  padding:40px 36px;
  width:100%;
  max-width:420px;
  box-shadow:var(--shadow);
}
.logo{
  display:flex;
  align-items:center;
  gap:10px;
  margin-bottom:28px;
}
.logo-icon{
  width:38px;height:38px;
  background:var(--primary);
  border-radius:10px;
  display:grid;place-items:center;
  font-size:20px;
  font-weight:700;
  color:#fff;
}
.logo-name{
  font-size:18px;
  font-weight:700;
  letter-spacing:-0.3px;
}
.logo-tag{
  font-size:11px;
  color:var(--text2);
  margin-top:1px;
}
h1{font-size:22px;font-weight:700;margin-bottom:6px;letter-spacing:-0.3px}
.subtitle{font-size:14px;color:var(--text2);margin-bottom:28px;line-height:1.5}
.form-group{margin-bottom:18px}
label{display:block;font-size:13px;font-weight:500;color:var(--text2);margin-bottom:6px}
input[type=text],input[type=email],input[type=tel],input[type=number]{
  width:100%;
  padding:12px 14px;
  background:var(--surface2);
  border:1px solid var(--border);
  border-radius:8px;
  color:var(--text);
  font-size:15px;
  outline:none;
  transition:border-color var(--transition);
}
input:focus{border-color:var(--primary)}
input::placeholder{color:var(--text3)}
.otp-input{
  text-align:center;
  font-size:28px;
  font-weight:700;
  letter-spacing:10px;
}
.btn{
  display:block;
  width:100%;
  padding:13px;
  background:var(--primary);
  color:#fff;
  font-size:15px;
  font-weight:600;
  border:none;
  border-radius:8px;
  cursor:pointer;
  transition:opacity var(--transition),transform var(--transition);
  text-decoration:none;
  text-align:center;
}
.btn:hover{opacity:.88;transform:translateY(-1px)}
.btn:active{transform:translateY(0);opacity:1}
.btn-ghost{
  background:transparent;
  border:1px solid var(--border);
  color:var(--text);
}
.btn-ghost:hover{border-color:var(--primary);color:var(--primary)}
.divider{
  display:flex;align-items:center;gap:12px;
  margin:20px 0;
  color:var(--text3);font-size:12px;
}
.divider::before,.divider::after{
  content:'';flex:1;height:1px;background:var(--border);
}
.social-grid{display:flex;flex-direction:column;gap:10px}
.social-btn{
  display:flex;align-items:center;gap:12px;
  padding:11px 16px;
  background:var(--surface2);
  border:1px solid var(--border);
  border-radius:8px;
  color:var(--text);
  font-size:14px;
  font-weight:500;
  text-decoration:none;
  cursor:pointer;
  transition:border-color var(--transition),background var(--transition);
  width:100%;
}
.social-btn:hover{border-color:var(--primary);background:#1e1e2e}
.social-icon{width:20px;height:20px;flex-shrink:0}
.error-box{
  background:#2a1f1f;
  border:1px solid #5a2020;
  border-radius:8px;
  padding:12px 14px;
  font-size:13px;
  color:#f87171;
  margin-bottom:20px;
  display:flex;gap:8px;align-items:flex-start;
}
.success-box{
  background:#1a2a1f;
  border:1px solid #205a30;
  border-radius:8px;
  padding:12px 14px;
  font-size:13px;
  color:#4ade80;
  margin-bottom:20px;
}
.back-link{
  display:block;margin-top:20px;
  text-align:center;
  font-size:13px;color:var(--text2);
  text-decoration:none;
}
.back-link:hover{color:var(--primary)}
.footer{
  margin-top:24px;
  font-size:11px;
  color:var(--text3);
  text-align:center;
  line-height:1.6;
}
.footer a{color:var(--text3);text-decoration:underline}
.method-tabs{display:flex;gap:4px;background:var(--surface2);border-radius:8px;padding:4px;margin-bottom:20px}
.method-tab{
  flex:1;padding:8px;border:none;background:none;
  color:var(--text2);font-size:13px;font-weight:500;
  border-radius:6px;cursor:pointer;transition:all var(--transition);
}
.method-tab.active{background:var(--surface);color:var(--text);box-shadow:0 1px 4px rgba(0,0,0,.4)}
.spinner{
  display:inline-block;width:16px;height:16px;
  border:2px solid rgba(255,255,255,.3);
  border-top-color:#fff;
  border-radius:50%;
  animation:spin .7s linear infinite;
  vertical-align:middle;margin-right:6px;
}
@keyframes spin{to{transform:rotate(360deg)}}
.step{display:none}
.step.active{display:block}
.consent-scope{
  display:flex;align-items:flex-start;gap:10px;
  padding:10px 0;border-bottom:1px solid var(--border);
  font-size:14px;
}
.consent-scope:last-child{border-bottom:none}
.scope-check{color:#4ade80;font-size:16px;flex-shrink:0;margin-top:1px}
.scope-name{font-weight:500}
.scope-desc{font-size:12px;color:var(--text2);margin-top:2px}
)CSS";

// ─────────────────────────────────────────────────────────────────────────────
// SVG icons for social providers
// ─────────────────────────────────────────────────────────────────────────────
static std::string provider_icon(const std::string& name) {
    if (name == "google") return R"(<svg class="social-icon" viewBox="0 0 24 24"><path fill="#4285F4" d="M22.56 12.25c0-.78-.07-1.53-.2-2.25H12v4.26h5.92c-.26 1.37-1.04 2.53-2.21 3.31v2.77h3.57c2.08-1.92 3.28-4.74 3.28-8.09z"/><path fill="#34A853" d="M12 23c2.97 0 5.46-.98 7.28-2.66l-3.57-2.77c-.98.66-2.23 1.06-3.71 1.06-2.86 0-5.29-1.93-6.16-4.53H2.18v2.84C3.99 20.53 7.7 23 12 23z"/><path fill="#FBBC05" d="M5.84 14.09c-.22-.66-.35-1.36-.35-2.09s.13-1.43.35-2.09V7.07H2.18C1.43 8.55 1 10.22 1 12s.43 3.45 1.18 4.93l3.66-2.84z"/><path fill="#EA4335" d="M12 5.38c1.62 0 3.06.56 4.21 1.64l3.15-3.15C17.45 2.09 14.97 1 12 1 7.7 1 3.99 3.47 2.18 7.07l3.66 2.84c.87-2.6 3.3-4.53 6.16-4.53z"/></svg>)";
    if (name == "apple")  return R"(<svg class="social-icon" viewBox="0 0 24 24" fill="#fff"><path d="M18.71 19.5c-.83 1.24-1.71 2.45-3.05 2.47-1.34.03-1.77-.79-3.29-.79-1.53 0-2 .77-3.27.82-1.31.05-2.3-1.32-3.14-2.53C4.25 17 2.94 12.45 4.7 9.39c.87-1.52 2.43-2.48 4.12-2.51 1.28-.02 2.5.87 3.29.87.78 0 2.26-1.07 3.8-.91.65.03 2.47.26 3.64 1.98-.09.06-2.17 1.28-2.15 3.81.03 3.02 2.65 4.03 2.68 4.04-.03.07-.42 1.44-1.38 2.83M13 3.5c.73-.83 1.94-1.46 2.94-1.5.13 1.17-.34 2.35-1.04 3.19-.69.85-1.83 1.51-2.95 1.42-.15-1.15.41-2.35 1.05-3.11z"/></svg>)";
    if (name == "facebook") return R"(<svg class="social-icon" viewBox="0 0 24 24"><path fill="#1877F2" d="M24 12.073c0-6.627-5.373-12-12-12s-12 5.373-12 12c0 5.99 4.388 10.954 10.125 11.854v-8.385H7.078v-3.47h3.047V9.43c0-3.007 1.792-4.669 4.533-4.669 1.312 0 2.686.235 2.686.235v2.953H15.83c-1.491 0-1.956.925-1.956 1.874v2.25h3.328l-.532 3.47h-2.796v8.385C19.612 23.027 24 18.062 24 12.073z"/></svg>)";
    if (name == "github")  return R"(<svg class="social-icon" viewBox="0 0 24 24" fill="#fff"><path d="M12 0C5.374 0 0 5.373 0 12c0 5.302 3.438 9.8 8.207 11.387.599.111.793-.261.793-.577v-2.234c-3.338.726-4.033-1.416-4.033-1.416-.546-1.387-1.333-1.756-1.333-1.756-1.089-.745.083-.729.083-.729 1.205.084 1.839 1.237 1.839 1.237 1.07 1.834 2.807 1.304 3.492.997.107-.775.418-1.305.762-1.604-2.665-.305-5.467-1.334-5.467-5.931 0-1.311.469-2.381 1.236-3.221-.124-.303-.535-1.524.117-3.176 0 0 1.008-.322 3.301 1.23A11.509 11.509 0 0112 5.803c1.02.005 2.047.138 3.006.404 2.291-1.552 3.297-1.23 3.297-1.23.653 1.653.242 2.874.118 3.176.77.84 1.235 1.911 1.235 3.221 0 4.609-2.807 5.624-5.479 5.921.43.372.823 1.102.823 2.222v3.293c0 .319.192.694.801.576C20.566 21.797 24 17.3 24 12c0-6.627-5.373-12-12-12z"/></svg>)";
    if (name == "microsoft") return R"(<svg class="social-icon" viewBox="0 0 24 24"><path fill="#f25022" d="M1 1h10v10H1z"/><path fill="#7fba00" d="M13 1h10v10H13z"/><path fill="#00a4ef" d="M1 13h10v10H1z"/><path fill="#ffb900" d="M13 13h10v10H13z"/></svg>)";
    if (name == "discord") return R"(<svg class="social-icon" viewBox="0 0 24 24" fill="#5865F2"><path d="M20.317 4.37a19.791 19.791 0 0 0-4.885-1.515.074.074 0 0 0-.079.037c-.21.375-.444.864-.608 1.25a18.27 18.27 0 0 0-5.487 0 12.64 12.64 0 0 0-.617-1.25.077.077 0 0 0-.079-.037A19.736 19.736 0 0 0 3.677 4.37a.07.07 0 0 0-.032.027C.533 9.046-.32 13.58.099 18.057a.082.082 0 0 0 .031.057 19.9 19.9 0 0 0 5.993 3.03.078.078 0 0 0 .084-.028c.462-.63.874-1.295 1.226-1.994a.076.076 0 0 0-.041-.106 13.107 13.107 0 0 1-1.872-.892.077.077 0 0 1-.008-.128 10.2 10.2 0 0 0 .372-.292.074.074 0 0 1 .077-.01c3.928 1.793 8.18 1.793 12.062 0a.074.074 0 0 1 .078.01c.12.098.246.198.373.292a.077.077 0 0 1-.006.127 12.299 12.299 0 0 1-1.873.892.077.077 0 0 0-.041.107c.36.698.772 1.362 1.225 1.993a.076.076 0 0 0 .084.028 19.839 19.839 0 0 0 6.002-3.03.077.077 0 0 0 .032-.054c.5-5.177-.838-9.674-3.549-13.66a.061.061 0 0 0-.031-.03z"/></svg>)";
    if (name == "linkedin") return R"(<svg class="social-icon" viewBox="0 0 24 24" fill="#0A66C2"><path d="M20.447 20.452h-3.554v-5.569c0-1.328-.027-3.037-1.852-3.037-1.853 0-2.136 1.445-2.136 2.939v5.667H9.351V9h3.414v1.561h.046c.477-.9 1.637-1.85 3.37-1.85 3.601 0 4.267 2.37 4.267 5.455v6.286zM5.337 7.433a2.062 2.062 0 0 1-2.063-2.065 2.064 2.064 0 1 1 2.063 2.065zm1.782 13.019H3.555V9h3.564v11.452zM22.225 0H1.771C.792 0 0 .774 0 1.729v20.542C0 23.227.792 24 1.771 24h20.451C23.2 24 24 23.227 24 22.271V1.729C24 .774 23.2 0 22.222 0h.003z"/></svg>)";
    if (name == "twitter") return R"(<svg class="social-icon" viewBox="0 0 24 24" fill="#fff"><path d="M18.244 2.25h3.308l-7.227 8.26 8.502 11.24H16.17l-4.714-6.231-5.401 6.231H2.744l7.73-8.835L1.254 2.25H8.08l4.259 5.63 5.905-5.63zm-1.161 17.52h1.833L7.084 4.126H5.117L17.083 19.77z"/></svg>)";
    if (name == "slack")   return R"(<svg class="social-icon" viewBox="0 0 24 24"><path fill="#E01E5A" d="M5.042 15.165a2.528 2.528 0 0 1-2.52 2.521 2.528 2.528 0 0 1-2.521-2.52 2.528 2.528 0 0 1 2.52-2.521h2.521v2.52z"/><path fill="#E01E5A" d="M6.313 15.165a2.528 2.528 0 0 1 2.521-2.52 2.528 2.528 0 0 1 2.521 2.52v6.313a2.528 2.528 0 0 1-2.52 2.52 2.528 2.528 0 0 1-2.522-2.52v-6.313z"/><path fill="#36C5F0" d="M8.834 5.042a2.528 2.528 0 0 1-2.521-2.52A2.528 2.528 0 0 1 8.834 0a2.528 2.528 0 0 1 2.521 2.521v2.521H8.834z"/><path fill="#36C5F0" d="M8.834 6.313a2.528 2.528 0 0 1 2.521 2.521 2.528 2.528 0 0 1-2.52 2.521H2.52A2.528 2.528 0 0 1 0 8.834a2.528 2.528 0 0 1 2.521-2.521h6.313z"/><path fill="#2EB67D" d="M18.956 8.834a2.528 2.528 0 0 1 2.521-2.521A2.528 2.528 0 0 1 24 8.834a2.528 2.528 0 0 1-2.521 2.521h-2.523V8.834z"/><path fill="#2EB67D" d="M17.688 8.834a2.528 2.528 0 0 1-2.523 2.521 2.527 2.527 0 0 1-2.52-2.52V2.521A2.527 2.527 0 0 1 15.165 0a2.528 2.528 0 0 1 2.523 2.521v6.313z"/><path fill="#ECB22E" d="M15.165 18.956a2.528 2.528 0 0 1 2.523 2.521A2.528 2.528 0 0 1 15.165 24a2.527 2.527 0 0 1-2.52-2.521v-2.523h2.52z"/><path fill="#ECB22E" d="M15.165 17.688a2.527 2.527 0 0 1-2.52-2.523 2.526 2.526 0 0 1 2.52-2.52h6.313A2.527 2.527 0 0 1 24 15.165a2.528 2.528 0 0 1-2.521 2.523h-6.314z"/></svg>)";
    if (name == "whatsapp") return R"(<svg class="social-icon" viewBox="0 0 24 24" fill="#25D366"><path d="M17.472 14.382c-.297-.149-1.758-.867-2.03-.967-.273-.099-.471-.148-.67.15-.197.297-.767.966-.94 1.164-.173.199-.347.223-.644.075-.297-.15-1.255-.463-2.39-1.475-.883-.788-1.48-1.761-1.653-2.059-.173-.297-.018-.458.13-.606.134-.133.298-.347.446-.52.149-.174.198-.298.298-.497.099-.198.05-.371-.025-.52-.075-.149-.669-1.612-.916-2.207-.242-.579-.487-.5-.669-.51-.173-.008-.371-.01-.57-.01-.198 0-.52.074-.792.372-.272.297-1.04 1.016-1.04 2.479 0 1.462 1.065 2.875 1.213 3.074.149.198 2.096 3.2 5.077 4.487.709.306 1.262.489 1.694.625.712.227 1.36.195 1.871.118.571-.085 1.758-.719 2.006-1.413.248-.694.248-1.289.173-1.413-.074-.124-.272-.198-.57-.347m-5.421 7.403h-.004a9.87 9.87 0 0 1-5.031-1.378l-.361-.214-3.741.982.998-3.648-.235-.374a9.86 9.86 0 0 1-1.51-5.26c.001-5.45 4.436-9.884 9.888-9.884 2.64 0 5.122 1.03 6.988 2.898a9.825 9.825 0 0 1 2.893 6.994c-.003 5.45-4.437 9.884-9.885 9.884m8.413-18.297A11.815 11.815 0 0 0 12.05 0C5.495 0 .16 5.335.157 11.892c0 2.096.547 4.142 1.588 5.945L.057 24l6.305-1.654a11.882 11.882 0 0 0 5.683 1.448h.005c6.554 0 11.89-5.335 11.893-11.893a11.821 11.821 0 0 0-3.48-8.413z"/></svg>)";
    // Generic key icon fallback
    return R"(<svg class="social-icon" viewBox="0 0 24 24" fill="#888"><circle cx="12" cy="12" r="10"/></svg>)";
}

static std::string provider_label(const std::string& name) {
    if (name == "google")    return "Continue with Google";
    if (name == "apple")     return "Continue with Apple";
    if (name == "facebook")  return "Continue with Facebook";
    if (name == "github")    return "Continue with GitHub";
    if (name == "microsoft") return "Continue with Microsoft";
    if (name == "discord")   return "Continue with Discord";
    if (name == "linkedin")  return "Continue with LinkedIn";
    if (name == "twitter")   return "Continue with X (Twitter)";
    if (name == "slack")     return "Continue with Slack";
    if (name == "whatsapp")  return "Continue with WhatsApp";
    return "Continue with " + name;
}

// ─────────────────────────────────────────────────────────────────────────────
// Login Page
// ─────────────────────────────────────────────────────────────────────────────
static std::string login_page(const LoginConfig& cfg,
                               const std::vector<std::string>& providers,
                               const std::string& redirect_uri = "",
                               const std::string& error = "") {
    // Build social buttons HTML
    std::string social_html;
    for (auto& p : providers) {
        if (p == "whatsapp") continue; // shown separately in tabs
        social_html += "<a class=\"social-btn\" href=\"/login/social/" + p + "?redirect_uri="
            + redirect_uri + "\">"
            + provider_icon(p)
            + "<span>" + provider_label(p) + "</span></a>\n";
    }

    bool has_whatsapp = false;
    for (auto& p : providers) if (p == "whatsapp") { has_whatsapp = true; break; }

    std::string logo_html;
    if (!cfg.brand_logo_url.empty())
        logo_html = "<img src=\"" + cfg.brand_logo_url + "\" alt=\"" + cfg.brand_name + "\" style=\"height:32px\">";
    else
        logo_html = "<div class=\"logo-icon\">" + std::string(1, cfg.brand_name[0]) + "</div>";

    std::string tabs_html;
    if (has_whatsapp) {
        tabs_html = R"(
<div class="method-tabs">
  <button class="method-tab active" onclick="switchTab('email')">Email</button>
  <button class="method-tab" onclick="switchTab('whatsapp')">WhatsApp</button>
</div>)";
    }

    std::string footer_html;
    if (!cfg.terms_url.empty() || !cfg.privacy_url.empty()) {
        footer_html = "<div class=\"footer\">By continuing, you agree to our ";
        if (!cfg.terms_url.empty())
            footer_html += "<a href=\"" + cfg.terms_url + "\">Terms</a>";
        if (!cfg.terms_url.empty() && !cfg.privacy_url.empty())
            footer_html += " &amp; ";
        if (!cfg.privacy_url.empty())
            footer_html += "<a href=\"" + cfg.privacy_url + "\">Privacy Policy</a>";
        footer_html += "</div>";
    }

    return "<!DOCTYPE html><html lang=\"en\"><head>"
        "<meta charset=\"UTF-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>Sign in · " + cfg.brand_name + "</title>"
        "<style>" + render(CSS, {
            {"PRIMARY_COLOR", cfg.brand_primary_color},
            {"ACCENT_COLOR",  cfg.brand_accent_color}
        }) + "</style></head><body>"
        "<div class=\"card\">"
        "<div class=\"logo\">"
        + logo_html +
        "<div><div class=\"logo-name\">" + cfg.brand_name + "</div>"
        "<div class=\"logo-tag\">" + cfg.brand_tagline + "</div></div></div>"
        "<h1>Welcome back</h1>"
        "<p class=\"subtitle\">Sign in to continue to " + cfg.brand_name + "</p>"
        + (error.empty() ? "" : "<div class=\"error-box\">⚠ " + error + "</div>")
        + tabs_html +
        // Email OTP step 1
        "<div id=\"step-email\" class=\"step active\">"
        "<form id=\"form-email\" onsubmit=\"submitEmail(event)\">"
        "<div class=\"form-group\">"
        "<label for=\"email\">Email address</label>"
        "<input type=\"email\" id=\"email\" name=\"email\" placeholder=\"you@example.com\" required autocomplete=\"email\">"
        "</div>"
        "<button type=\"submit\" class=\"btn\" id=\"btn-email\">Send verification code</button>"
        "</form></div>"
        // Email OTP step 2
        "<div id=\"step-otp\" class=\"step\">"
        "<p class=\"subtitle\" id=\"otp-hint\">Enter the 6-digit code sent to your email.</p>"
        "<form id=\"form-otp\" onsubmit=\"submitOtp(event)\">"
        "<div class=\"form-group\">"
        "<label for=\"otp\">Verification code</label>"
        "<input type=\"number\" id=\"otp\" name=\"otp\" class=\"otp-input\" placeholder=\"000000\" maxlength=\"6\" required autocomplete=\"one-time-code\">"
        "</div>"
        "<input type=\"hidden\" id=\"challenge_id\" name=\"challenge_id\">"
        "<button type=\"submit\" class=\"btn\" id=\"btn-otp\">Verify &amp; Sign in</button>"
        "</form>"
        "<a href=\"#\" class=\"back-link\" onclick=\"showStep('email');\">← Use a different email</a>"
        "</div>"
        // WhatsApp OTP
        + (has_whatsapp ? std::string(
        "<div id=\"step-whatsapp\" class=\"step\">"
        "<form id=\"form-wa\" onsubmit=\"submitWhatsApp(event)\">"
        "<div class=\"form-group\">"
        "<label for=\"phone\">WhatsApp number (E.164)</label>"
        "<input type=\"tel\" id=\"phone\" name=\"phone\" placeholder=\"+1234567890\" required autocomplete=\"tel\">"
        "</div>"
        "<button type=\"submit\" class=\"btn\">Send WhatsApp code</button>"
        "</form></div>"
        "<div id=\"step-wa-otp\" class=\"step\">"
        "<p class=\"subtitle\">Enter the code sent to your WhatsApp.</p>"
        "<form id=\"form-wa-otp\" onsubmit=\"submitWaOtp(event)\">"
        "<div class=\"form-group\">"
        "<label for=\"wa-otp\">WhatsApp code</label>"
        "<input type=\"number\" id=\"wa-otp\" class=\"otp-input\" placeholder=\"000000\" maxlength=\"6\" required>"
        "</div>"
        "<input type=\"hidden\" id=\"wa-challenge-id\">"
        "<button type=\"submit\" class=\"btn\">Verify &amp; Sign in</button>"
        "</form>"
        "<a href=\"#\" class=\"back-link\" onclick=\"switchTab('whatsapp');\">← Change number</a>"
        "</div>"
        ) : "")
        + (!social_html.empty() ? "<div class=\"divider\">or</div><div class=\"social-grid\">" + social_html + "</div>" : "")
        + footer_html +
        "</div>"
        // Inline JS
        R"(
<script>
var challengeId = '', redirectUri = ')" + redirect_uri + R"(';
function showStep(id){
  document.querySelectorAll('.step').forEach(function(el){el.classList.remove('active')});
  document.getElementById('step-'+id).classList.add('active');
}
function switchTab(tab){
  document.querySelectorAll('.method-tab').forEach(function(el,i){
    el.classList.toggle('active', (tab==='email'&&i===0)||(tab==='whatsapp'&&i===1));
  });
  showStep(tab);
}
function submitEmail(e){
  e.preventDefault();
  var email = document.getElementById('email').value;
  var btn = document.getElementById('btn-email');
  btn.innerHTML='<span class="spinner"></span>Sending...';
  btn.disabled=true;
  fetch('/login/start',{method:'POST',headers:{'Content-Type':'application/json'},
    body:JSON.stringify({identifier:email})})
  .then(function(r){return r.json()})
  .then(function(d){
    if(d.response&&d.response.code===1){
      challengeId=d.response.payload.resource.challenge_id;
      document.getElementById('challenge_id').value=challengeId;
      document.getElementById('otp-hint').textContent='Enter the 6-digit code sent to '+email;
      showStep('otp');
    } else {
      btn.innerHTML='Send verification code';btn.disabled=false;
      alert(d.response&&d.response.payload?d.response.payload.message:'Error, try again.');
    }
  }).catch(function(e){btn.innerHTML='Send verification code';btn.disabled=false;alert('Network error');});
}
function submitOtp(e){
  e.preventDefault();
  var otp=document.getElementById('otp').value;
  var btn=document.getElementById('btn-otp');
  btn.innerHTML='<span class="spinner"></span>Verifying...';
  btn.disabled=true;
  fetch('/login/verify',{method:'POST',headers:{'Content-Type':'application/json'},
    body:JSON.stringify({challenge_id:challengeId,otp:otp})})
  .then(function(r){return r.json()})
  .then(function(d){
    if(d.response&&d.response.code===1){
      window.location.href=redirectUri||'/';
    } else {
      btn.innerHTML='Verify & Sign in';btn.disabled=false;
      alert(d.response&&d.response.payload?d.response.payload.message:'Invalid code');
    }
  }).catch(function(e){btn.innerHTML='Verify & Sign in';btn.disabled=false;alert('Network error');});
}
function submitWhatsApp(e){
  e.preventDefault();
  var phone=document.getElementById('phone').value;
  fetch('/login/whatsapp/start',{method:'POST',headers:{'Content-Type':'application/json'},
    body:JSON.stringify({phone:phone})})
  .then(function(r){return r.json()})
  .then(function(d){
    if(d.response&&d.response.code===1){
      document.getElementById('wa-challenge-id').value=d.response.payload.resource.challenge_id;
      showStep('wa-otp');
    } else {
      alert(d.response&&d.response.payload?d.response.payload.message:'Error');
    }
  });
}
function submitWaOtp(e){
  e.preventDefault();
  var otp=document.getElementById('wa-otp').value;
  var cid=document.getElementById('wa-challenge-id').value;
  fetch('/login/whatsapp/verify',{method:'POST',headers:{'Content-Type':'application/json'},
    body:JSON.stringify({challenge_id:cid,otp:otp})})
  .then(function(r){return r.json()})
  .then(function(d){
    if(d.response&&d.response.code===1){window.location.href=redirectUri||'/';}
    else{alert(d.response&&d.response.payload?d.response.payload.message:'Invalid code');}
  });
}
</script>
</body></html>)";
}

// ─────────────────────────────────────────────────────────────────────────────
// Consent Page (OAuth authorization prompt)
// ─────────────────────────────────────────────────────────────────────────────
static std::string consent_page(const LoginConfig& cfg,
                                  const std::string& client_name,
                                  const std::string& client_id,
                                  const std::vector<std::string>& scopes,
                                  const std::string& redirect_uri,
                                  const std::string& state,
                                  const std::string& error = "") {
    std::string scopes_html;
    for (auto& s : scopes) {
        std::string desc;
        if (s == "openid")  desc = "Verify your identity";
        else if (s == "email")   desc = "Access your email address";
        else if (s == "profile") desc = "Access your profile information (name, photo)";
        else if (s == "offline_access") desc = "Stay signed in without re-authorizing";
        else desc = "Access: " + s;
        scopes_html += "<div class=\"consent-scope\"><span class=\"scope-check\">✓</span>"
            "<div><div class=\"scope-name\">" + s + "</div>"
            "<div class=\"scope-desc\">" + desc + "</div></div></div>";
    }

    return "<!DOCTYPE html><html lang=\"en\"><head>"
        "<meta charset=\"UTF-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>Authorize · " + cfg.brand_name + "</title>"
        "<style>" + render(CSS, {
            {"PRIMARY_COLOR", cfg.brand_primary_color},
            {"ACCENT_COLOR",  cfg.brand_accent_color}
        }) + "</style></head><body>"
        "<div class=\"card\">"
        "<div class=\"logo\"><div class=\"logo-icon\">" + std::string(1, cfg.brand_name[0]) + "</div>"
        "<div><div class=\"logo-name\">" + cfg.brand_name + "</div>"
        "<div class=\"logo-tag\">Authorization Request</div></div></div>"
        "<h1>Authorize " + client_name + "</h1>"
        "<p class=\"subtitle\"><strong>" + client_name + "</strong> is requesting access to your account.</p>"
        + (error.empty() ? "" : "<div class=\"error-box\">⚠ " + error + "</div>")
        + "<div style=\"margin:20px 0;padding:16px;background:var(--surface2);border-radius:8px;border:1px solid var(--border)\">"
        "<p style=\"font-size:12px;color:var(--text2);margin-bottom:12px;\">This app will be able to:</p>"
        + scopes_html + "</div>"
        "<form action=\"/consent/approve\" method=\"POST\">"
        "<input type=\"hidden\" name=\"client_id\" value=\"" + client_id + "\">"
        "<input type=\"hidden\" name=\"redirect_uri\" value=\"" + redirect_uri + "\">"
        "<input type=\"hidden\" name=\"state\" value=\"" + state + "\">"
        "<button type=\"submit\" class=\"btn\" style=\"margin-bottom:10px\">Allow Access</button>"
        "</form>"
        "<form action=\"/consent/deny\" method=\"POST\">"
        "<input type=\"hidden\" name=\"client_id\" value=\"" + client_id + "\">"
        "<input type=\"hidden\" name=\"redirect_uri\" value=\"" + redirect_uri + "\">"
        "<input type=\"hidden\" name=\"state\" value=\"" + state + "\">"
        "<button type=\"submit\" class=\"btn btn-ghost\">Deny</button>"
        "</form>"
        "<div class=\"footer\" style=\"margin-top:20px\">Authorizing will redirect you to " + redirect_uri + "</div>"
        "</div></body></html>";
}

// ─────────────────────────────────────────────────────────────────────────────
// Error Page
// ─────────────────────────────────────────────────────────────────────────────
static std::string error_page(const LoginConfig& cfg,
                               const std::string& message,
                               const std::string& detail = "") {
    return "<!DOCTYPE html><html lang=\"en\"><head>"
        "<meta charset=\"UTF-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>Error · " + cfg.brand_name + "</title>"
        "<style>" + render(CSS, {
            {"PRIMARY_COLOR", cfg.brand_primary_color},
            {"ACCENT_COLOR",  cfg.brand_accent_color}
        }) + "</style></head><body>"
        "<div class=\"card\">"
        "<div class=\"logo\"><div class=\"logo-icon\">!</div>"
        "<div><div class=\"logo-name\">" + cfg.brand_name + "</div></div></div>"
        "<h1>Something went wrong</h1>"
        "<div class=\"error-box\" style=\"margin-top:16px\">⚠ " + message + "</div>"
        + (detail.empty() ? "" : "<p style=\"font-size:12px;color:var(--text3);margin-top:8px\">" + detail + "</p>")
        + "<a href=\"/login\" class=\"btn\" style=\"margin-top:24px\">← Back to login</a>"
        "</div></body></html>";
}

// ─────────────────────────────────────────────────────────────────────────────
// Logged Out Page
// ─────────────────────────────────────────────────────────────────────────────
static std::string logged_out_page(const LoginConfig& cfg) {
    return "<!DOCTYPE html><html lang=\"en\"><head>"
        "<meta charset=\"UTF-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>Signed out · " + cfg.brand_name + "</title>"
        "<style>" + render(CSS, {
            {"PRIMARY_COLOR", cfg.brand_primary_color},
            {"ACCENT_COLOR",  cfg.brand_accent_color}
        }) + "</style></head><body>"
        "<div class=\"card\">"
        "<div class=\"logo\"><div class=\"logo-icon\">" + std::string(1, cfg.brand_name[0]) + "</div>"
        "<div><div class=\"logo-name\">" + cfg.brand_name + "</div></div></div>"
        "<h1>You're signed out</h1>"
        "<p class=\"subtitle\">You've been successfully signed out. See you next time!</p>"
        "<a href=\"/login\" class=\"btn\" style=\"margin-top:24px\">Sign in again</a>"
        "</div></body></html>";
}

} // namespace pages
} // namespace schichtid
