#pragma once
#include <string>
#include "../../includes/libs/json.hpp"
#include "mail_config.h"
#include "smtp_sender.h"

namespace schichtid {

struct ApiOut {
  int code{0};
  std::string message;
  nlohmann::json resource = nlohmann::json::object();
};

static inline bool looks_like_email(const std::string& s) {
  return s.find('@') != std::string::npos;
}

static inline std::string otp_subject() {
  return "Your SchichtID verification code";
}

static inline std::string otp_body(const std::string& code, int ttl_seconds) {
  std::string m;
  m += "Your SchichtID verification code is: " + code + "\n\n";
  m += "This code expires in " + std::to_string(ttl_seconds) + " seconds.\n";
  m += "If you did not request this, ignore this message.\n";
  return m;
}

class MailService {
public:
  explicit MailService(const MailConfig& cfg)
    : cfg_(cfg),
      smtp_(cfg.smtp_host, cfg.smtp_port, cfg.smtp_use_tls, cfg.smtp_use_ssl,
            cfg.smtp_user, cfg.smtp_pass, cfg.from_email, cfg.from_name) {}

  ApiOut send_otp(const nlohmann::json& in) {
    if (!in.contains("identifier") || !in["identifier"].is_string())
      return {0, "identifier required"};
    if (!in.contains("type") || !in["type"].is_string())
      return {0, "type required"};
    if (!in.contains("code") || !in["code"].is_string())
      return {0, "code required"};

    const std::string identifier = in["identifier"].get<std::string>();
    const std::string type = in["type"].get<std::string>();
    const std::string code = in["code"].get<std::string>();
    const int ttl = in.value("ttl_seconds", 300);

    if (type == "email") {
      if (!cfg_.smtp_enabled) return {0, "smtp disabled"};
      if (!looks_like_email(identifier)) return {0, "invalid email identifier"};

      auto r = smtp_.send_text_email(identifier, otp_subject(), otp_body(code, ttl));
      if (!r.ok) return {0, std::string("smtp send failed: ") + r.error};

      ApiOut out;
      out.code = 1;
      out.message = "sent";
      out.resource = {{"method","email"}};
      return out;
    }

    if (type == "whatsapp") {
      // Stub: plug provider later (Meta Cloud API / Twilio / etc.)
      if (!cfg_.whatsapp_enabled) {
        return {0, "whatsapp not enabled"};
      }
      ApiOut out;
      out.code = 1;
      out.message = "queued";
      out.resource = {{"method","whatsapp"}};
      return out;
    }

    return {0, "unknown type"};
  }

private:
  MailConfig cfg_;
  SmtpSender smtp_;
};

} // namespace schichtid
