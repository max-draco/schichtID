#include "smtp_sender.h"
#include <curl/curl.h>
#include <sstream>
#include <cstring>

namespace schichtid {

static std::string make_smtp_url(const std::string& host, int port, bool use_ssl) {
  std::ostringstream os;
  os << (use_ssl ? "smtps://" : "smtp://") << host << ":" << port;
  return os.str();
}

struct UploadStatus {
  size_t bytes_read = 0;
  std::string payload;
};

static size_t payload_source(void* ptr, size_t size, size_t nmemb, void* userp) {
  UploadStatus* upload = static_cast<UploadStatus*>(userp);
  const size_t buffer_size = size * nmemb;

  if (upload->bytes_read >= upload->payload.size()) return 0;

  size_t copy_size = upload->payload.size() - upload->bytes_read;
  if (copy_size > buffer_size) copy_size = buffer_size;

  memcpy(ptr, upload->payload.data() + upload->bytes_read, copy_size);
  upload->bytes_read += copy_size;
  return copy_size;
}

SmtpSender::SmtpSender(std::string host, int port,
                       bool use_tls, bool use_ssl,
                       std::string user, std::string pass,
                       std::string from_email, std::string from_name)
  : host_(std::move(host)),
    port_(port),
    use_tls_(use_tls),
    use_ssl_(use_ssl),
    user_(std::move(user)),
    pass_(std::move(pass)),
    from_email_(std::move(from_email)),
    from_name_(std::move(from_name)) {}

SmtpResult SmtpSender::send_text_email(const std::string& to,
                                       const std::string& subject,
                                       const std::string& body_text) {
  SmtpResult res;

  CURL* curl = curl_easy_init();
  if (!curl) {
    res.ok = false;
    res.error = "curl_easy_init failed";
    return res;
  }

  const std::string url = make_smtp_url(host_, port_, use_ssl_);

  // Basic RFC 5322 email
  std::ostringstream msg;
  msg << "To: <" << to << ">\r\n";
  msg << "From: " << from_name_ << " <" << from_email_ << ">\r\n";
  msg << "Subject: " << subject << "\r\n";
  msg << "MIME-Version: 1.0\r\n";
  msg << "Content-Type: text/plain; charset=utf-8\r\n";
  msg << "\r\n";
  msg << body_text << "\r\n";

  UploadStatus upload;
  upload.payload = msg.str();

  struct curl_slist* recipients = nullptr;
  recipients = curl_slist_append(recipients, ("<" + to + ">").c_str());

  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_USERNAME, user_.c_str());
  curl_easy_setopt(curl, CURLOPT_PASSWORD, pass_.c_str());
  curl_easy_setopt(curl, CURLOPT_MAIL_FROM, ("<" + from_email_ + ">").c_str());
  curl_easy_setopt(curl, CURLOPT_MAIL_RCPT, recipients);

  // Upload
  curl_easy_setopt(curl, CURLOPT_READFUNCTION, payload_source);
  curl_easy_setopt(curl, CURLOPT_READDATA, &upload);
  curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);

  // STARTTLS
  if (use_tls_ && !use_ssl_) {
    curl_easy_setopt(curl, CURLOPT_USE_SSL, (long)CURLUSESSL_ALL);
  }

  // Reasonable timeouts
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 4000L);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 8000L);

  CURLcode code = curl_easy_perform(curl);

  if (code != CURLE_OK) {
    res.ok = false;
    res.error = curl_easy_strerror(code);
  } else {
    res.ok = true;
  }

  curl_slist_free_all(recipients);
  curl_easy_cleanup(curl);
  return res;
}

} // namespace schichtid
