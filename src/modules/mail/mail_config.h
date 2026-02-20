#pragma once
#include <string>

namespace schichtid {

struct MailConfig {
  // HTTP
  int port = 1888;
  std::string bind = "0.0.0.0";

  // SMTP
  bool smtp_enabled = true;
  std::string smtp_host;
  int smtp_port = 587;        // 587 STARTTLS, 465 SMTPS
  bool smtp_use_tls = true;   // STARTTLS
  bool smtp_use_ssl = false;  // SMTPS
  bool smtp_verify_tls = true;

  std::string smtp_user;
  std::string smtp_pass;

  // From
  std::string from_email;
  std::string from_name = "SchichtID";

  // WhatsApp (optional / stub support)
  bool whatsapp_enabled = false;
  std::string whatsapp_provider_url;
  std::string whatsapp_api_key;
};

} // namespace schichtid
