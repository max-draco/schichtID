#include <cstdlib>
#include <string>
#include <algorithm>

#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"

#include "mail_config.h"
#include "mail_routes.h"

using json = nlohmann::json;

// -----------------------------
// Small env helpers
// -----------------------------
static std::string env_s(const char* k, const std::string& def = "") {
  const char* v = std::getenv(k);
  return (v && *v) ? std::string(v) : def;
}

static int env_i(const char* k, int def) {
  const char* v = std::getenv(k);
  if (!v || !*v) return def;
  try { return std::stoi(v); }
  catch (...) { return def; }
}

static bool env_b(const char* k, bool def) {
  const char* v = std::getenv(k);
  if (!v || !*v) return def;
  std::string s(v);
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c){ return (char)std::tolower(c); });
  return (s == "1" || s == "true" || s == "yes" || s == "y" || s == "on");
}

static std::string mask_secret(const std::string& s) {
  if (s.empty()) return "";
  if (s.size() <= 4) return "****";
  return s.substr(0, 2) + "****" + s.substr(s.size() - 2);
}

// -----------------------------
// Load config from ENV
// Priority:
// 1) SCHICHTID_* keys
// 2) MAIL_* keys
// 3) SMTP_* keys
// -----------------------------
static schichtid::MailConfig load_mail_cfg_from_env() {
  schichtid::MailConfig c;

  // HTTP bind/port
  c.port = env_i("SCHICHTID_MAIL_PORT", env_i("MAIL_PORT", 1888));
  c.bind = env_s("MAIL_BIND", "0.0.0.0");

  // SMTP toggles
  c.smtp_enabled = env_b("SMTP_ENABLED", true);
  c.smtp_host    = env_s("SMTP_HOST", "");
  c.smtp_port    = env_i("SMTP_PORT", 587);

  // TLS modes:
  // 587 -> STARTTLS (smtp_use_tls=true, smtp_use_ssl=false)
  // 465 -> SMTPS   (smtp_use_ssl=true, smtp_use_tls=false)
  c.smtp_use_tls = env_b("SMTP_TLS_REQUIRED", env_b("SMTP_USE_TLS", true));
  c.smtp_use_ssl = env_b("SMTP_USE_SSL", false);

  // TLS verify (secure default)
  c.smtp_verify_tls = env_b("SMTP_VERIFY_TLS", true);

  // Creds
  c.smtp_user = env_s("SMTP_USER", "");
  c.smtp_pass = env_s("SMTP_PASS", "");

  // From (prefer MAIL_FROM)
  c.from_email = env_s("MAIL_FROM", env_s("SMTP_FROM", ""));
  if (c.from_email.empty()) c.from_email = c.smtp_user;
  c.from_name  = env_s("SMTP_FROM_NAME", "SchichtID");

  // WhatsApp (optional/stub)
  c.whatsapp_enabled      = env_b("SCHICHTID_MFA_WHATSAPP_ENABLED", env_b("WHATSAPP_ENABLED", false));
  c.whatsapp_provider_url = env_s("WHATSAPP_PROVIDER_URL", "");
  c.whatsapp_api_key      = env_s("WHATSAPP_API_KEY", "");

  // Sensible default host
  if (c.smtp_host.empty()) c.smtp_host = "localhost";

  return c;
}

// -----------------------------
// Basic config validation
// -----------------------------
static std::string validate_cfg(const schichtid::MailConfig& c) {
  if (c.port <= 0 || c.port > 65535) return "invalid MAIL_PORT";
  if (c.bind.empty()) return "MAIL_BIND empty";

  if (c.smtp_enabled) {
    if (c.smtp_host.empty()) return "SMTP_HOST required when SMTP_ENABLED=true";
    if (c.smtp_port <= 0 || c.smtp_port > 65535) return "invalid SMTP_PORT";
    if (c.smtp_user.empty()) return "SMTP_USER required when SMTP_ENABLED=true";
    if (c.smtp_pass.empty()) return "SMTP_PASS required when SMTP_ENABLED=true";
    if (c.smtp_use_tls && c.smtp_use_ssl) return "invalid SMTP mode: both STARTTLS and SSL enabled";
  }
  return "";
}

int main() {
  auto cfg = load_mail_cfg_from_env();

  // Log loaded config (safe)
  CROW_LOG_INFO << "[mail] bind=" << cfg.bind << " port=" << cfg.port;
  CROW_LOG_INFO << "[mail] smtp_enabled=" << (cfg.smtp_enabled ? "true" : "false")
                << " host=" << cfg.smtp_host
                << " port=" << cfg.smtp_port
                << " starttls=" << (cfg.smtp_use_tls ? "true" : "false")
                << " ssl=" << (cfg.smtp_use_ssl ? "true" : "false")
                << " verify_tls=" << (cfg.smtp_verify_tls ? "true" : "false")
                << " user=" << cfg.smtp_user
                << " pass=" << mask_secret(cfg.smtp_pass)
                << " from=" << cfg.from_email
                << " from_name=" << cfg.from_name
                << " whatsapp=" << (cfg.whatsapp_enabled ? "true" : "false");

  const std::string err = validate_cfg(cfg);
  if (!err.empty()) {
    CROW_LOG_ERROR << "[mail] config error: " << err;
    return 2;
  }

  schichtid::MailService svc(cfg);

  crow::SimpleApp app;

  CROW_ROUTE(app, "/health").methods("GET"_method)([]{
    json j = {{"ok", true}};
    return crow::response{200, j.dump()};
  });

  CROW_ROUTE(app, "/v1/mail/otp").methods("POST"_method)(
    [&](const crow::request& req){
      try {
        auto in = json::parse(req.body.empty() ? "{}" : req.body);
        auto out = svc.send_otp(in);

        json j;
        j["code"] = out.code;
        j["message"] = out.message;
        j["resource"] = out.resource;

        return crow::response{ out.code ? 200 : 400, j.dump() };
      } catch (const std::exception& e) {
        json j = {{"code",0},{"message", std::string("bad json: ") + e.what()}, {"resource", json::object()}};
        return crow::response{400, j.dump()};
      }
    }
  );

  app.bindaddr(cfg.bind).port(cfg.port).multithreaded().run();
  return 0;
}
