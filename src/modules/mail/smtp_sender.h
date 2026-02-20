#pragma once
#include <string>

namespace schichtid {

struct SmtpResult {
  bool ok{false};
  std::string error;
};

class SmtpSender {
public:
  SmtpSender(std::string host, int port,
             bool use_tls, bool use_ssl,
             std::string user, std::string pass,
             std::string from_email, std::string from_name);

  SmtpResult send_text_email(const std::string& to,
                             const std::string& subject,
                             const std::string& body_text);

private:
  std::string host_;
  int port_;
  bool use_tls_;
  bool use_ssl_;
  std::string user_;
  std::string pass_;
  std::string from_email_;
  std::string from_name_;
};

} // namespace schichtid
