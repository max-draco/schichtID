#pragma once
// social_providers.h
// OAuth 2.0 / OpenID Connect social provider implementations.
// Each provider: build_auth_url(), exchange_code(), fetch_profile()
//
// Uses libcurl for HTTP and nlohmann/json for JSON.
// Apple uses OpenSSL for P8 key signing.
//
// Flow per provider:
//   1. login_service GET /login/social/{provider}
//      → build_auth_url() → 302 redirect to provider
//   2. Provider redirects to /login/social/{provider}/callback?code=...&state=...
//      → exchange_code() → access_token
//      → fetch_profile() → SocialProfile
//   3. login_service calls auth_service POST /v1/auth/social/link
//      → get session cookie → redirect to final destination

#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <stdexcept>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/hmac.h>
#include <curl/curl.h>
#include "../../../includes/libs/json.hpp"
#include "../config.h"

namespace schichtid {

// ─────────────────────────────────────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────────────────────────────────────

// URL-encode a string
static std::string url_encode(const std::string& s) {
    CURL* curl = curl_easy_init();
    if (!curl) return s;
    char* enc = curl_easy_escape(curl, s.c_str(), (int)s.size());
    std::string out = enc ? std::string(enc) : s;
    if (enc) curl_free(enc);
    curl_easy_cleanup(curl);
    return out;
}

// Build query string from key=value pairs
static std::string build_query(const std::map<std::string, std::string>& params) {
    std::string out;
    for (auto& kv : params) {
        if (!out.empty()) out += "&";
        out += url_encode(kv.first) + "=" + url_encode(kv.second);
    }
    return out;
}

// libcurl write callback
static size_t curl_write(char* ptr, size_t size, size_t nmemb, std::string* s) {
    s->append(ptr, size * nmemb);
    return size * nmemb;
}

// HTTP GET with headers → response body
static std::string http_get(const std::string& url,
                             const std::vector<std::string>& headers = {}) {
    CURL* curl = curl_easy_init();
    if (!curl) throw std::runtime_error("curl_easy_init failed");
    std::string body;
    curl_slist* hdrs = nullptr;
    for (auto& h : headers) hdrs = curl_slist_append(hdrs, h.c_str());
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    CURLcode rc = curl_easy_perform(curl);
    if (hdrs) curl_slist_free_all(hdrs);
    curl_easy_cleanup(curl);
    if (rc != CURLE_OK) throw std::runtime_error(std::string("HTTP GET failed: ") + curl_easy_strerror(rc));
    return body;
}

// HTTP POST form-encoded → response body
static std::string http_post_form(const std::string& url,
                                   const std::map<std::string, std::string>& fields,
                                   const std::vector<std::string>& headers = {}) {
    CURL* curl = curl_easy_init();
    if (!curl) throw std::runtime_error("curl_easy_init failed");
    std::string body;
    std::string post_data = build_query(fields);
    curl_slist* hdrs = nullptr;
    for (auto& h : headers) hdrs = curl_slist_append(hdrs, h.c_str());
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, post_data.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    CURLcode rc = curl_easy_perform(curl);
    if (hdrs) curl_slist_free_all(hdrs);
    curl_easy_cleanup(curl);
    if (rc != CURLE_OK) throw std::runtime_error(std::string("HTTP POST failed: ") + curl_easy_strerror(rc));
    return body;
}

// HTTP POST JSON body → response body
static std::string http_post_json_str(const std::string& url,
                                       const std::string& json_body,
                                       const std::vector<std::string>& headers = {}) {
    CURL* curl = curl_easy_init();
    if (!curl) throw std::runtime_error("curl_easy_init failed");
    std::string body;
    curl_slist* hdrs = curl_slist_append(nullptr, "Content-Type: application/json");
    for (auto& h : headers) hdrs = curl_slist_append(hdrs, h.c_str());
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json_body.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    CURLcode rc = curl_easy_perform(curl);
    curl_slist_free_all(hdrs);
    curl_easy_cleanup(curl);
    if (rc != CURLE_OK) throw std::runtime_error(std::string("HTTP POST JSON failed: ") + curl_easy_strerror(rc));
    return body;
}

// Base64url encode (no padding)
static std::string base64url_encode(const std::string& data) {
    static const char* b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int val = 0, valb = -6;
    for (unsigned char c : data) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) { out.push_back(b64[(val >> valb) & 0x3F]); valb -= 6; }
    }
    if (valb > -6) out.push_back(b64[((val << 8) >> (valb + 8)) & 0x3F]);
    // Convert to base64url
    for (char& c : out) { if (c == '+') c = '-'; else if (c == '/') c = '_'; }
    return out;
}

// ─────────────────────────────────────────────────────────────────────────────
// SocialProfile — normalized user info from any provider
// ─────────────────────────────────────────────────────────────────────────────
struct SocialProfile {
    std::string provider;
    std::string provider_user_id;
    std::string email;
    std::string display_name;
    std::string picture_url;
    std::string locale;
    nlohmann::json raw;   // full provider response
};

// ─────────────────────────────────────────────────────────────────────────────
// Base provider interface
// ─────────────────────────────────────────────────────────────────────────────
struct OAuthProvider {
    std::string name;
    virtual ~OAuthProvider() = default;

    // Build the URL to redirect the user to (provider login page)
    virtual std::string build_auth_url(const std::string& state,
                                        const std::string& callback_url,
                                        const std::string& nonce = "",
                                        const std::string& code_verifier = "") const = 0;

    // Exchange authorization code for access token
    virtual std::string exchange_code(const std::string& code,
                                       const std::string& callback_url,
                                       const std::string& code_verifier = "") const = 0;

    // Fetch user profile using access token
    virtual SocialProfile fetch_profile(const std::string& access_token,
                                         const std::string& id_token = "") const = 0;
};

// ─────────────────────────────────────────────────────────────────────────────
// Google
// ─────────────────────────────────────────────────────────────────────────────
struct GoogleProvider : public OAuthProvider {
    std::string client_id, client_secret, scopes;
    GoogleProvider(const LoginConfig& cfg) {
        name = "google";
        client_id     = cfg.google_client_id;
        client_secret = cfg.google_client_secret;
        scopes        = cfg.google_scopes;
    }

    std::string build_auth_url(const std::string& state,
                                const std::string& callback_url,
                                const std::string& nonce,
                                const std::string&) const override {
        std::map<std::string, std::string> p = {
            {"client_id",     client_id},
            {"redirect_uri",  callback_url},
            {"response_type", "code"},
            {"scope",         scopes},
            {"state",         state},
            {"access_type",   "offline"},
        };
        if (!nonce.empty()) p["nonce"] = nonce;
        return "https://accounts.google.com/o/oauth2/v2/auth?" + build_query(p);
    }

    std::string exchange_code(const std::string& code,
                               const std::string& callback_url,
                               const std::string&) const override {
        auto resp = http_post_form("https://oauth2.googleapis.com/token", {
            {"code",          code},
            {"client_id",     client_id},
            {"client_secret", client_secret},
            {"redirect_uri",  callback_url},
            {"grant_type",    "authorization_code"},
        });
        auto j = nlohmann::json::parse(resp);
        if (!j.contains("access_token")) throw std::runtime_error("Google token exchange failed: " + resp);
        return j["access_token"].get<std::string>();
    }

    SocialProfile fetch_profile(const std::string& access_token,
                                 const std::string&) const override {
        auto resp = http_get("https://openidconnect.googleapis.com/v1/userinfo",
                              {"Authorization: Bearer " + access_token});
        auto j = nlohmann::json::parse(resp);
        SocialProfile p;
        p.provider         = "google";
        p.provider_user_id = j.value("sub",            "");
        p.email            = j.value("email",          "");
        p.display_name     = j.value("name",           "");
        p.picture_url      = j.value("picture",        "");
        p.locale           = j.value("locale",         "en");
        p.raw              = j;
        if (p.provider_user_id.empty()) throw std::runtime_error("Google profile missing sub");
        return p;
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// Apple (Sign in with Apple)
// Special: client_secret is a JWT signed with a P8 private key.
// User name/email only provided on FIRST login (in id_token).
// ─────────────────────────────────────────────────────────────────────────────
struct AppleProvider : public OAuthProvider {
    std::string client_id, team_id, key_id, private_key_path, scopes;

    AppleProvider(const LoginConfig& cfg) {
        name             = "apple";
        client_id        = cfg.apple_client_id;
        team_id          = cfg.apple_team_id;
        key_id           = cfg.apple_key_id;
        private_key_path = cfg.apple_private_key_path;
        scopes           = cfg.apple_scopes;
    }

    // Build a signed JWT client_secret using the P8 key
    std::string build_client_secret() const {
        // Read P8 private key file
        FILE* f = fopen(private_key_path.c_str(), "r");
        if (!f) throw std::runtime_error("Cannot open Apple P8 key: " + private_key_path);
        EVP_PKEY* pkey = PEM_read_PrivateKey(f, nullptr, nullptr, nullptr);
        fclose(f);
        if (!pkey) throw std::runtime_error("Failed to read Apple P8 private key");

        // Build header + payload
        long long now = (long long)time(nullptr);
        std::string header_json  = R"({"alg":"ES256","kid":")" + key_id + R"("})";
        std::string payload_json = "{"
            "\"iss\":\"" + team_id + "\","
            "\"iat\":" + std::to_string(now) + ","
            "\"exp\":" + std::to_string(now + 15776999) + ","   // ~6 months max
            "\"aud\":\"https://appleid.apple.com\","
            "\"sub\":\"" + client_id + "\""
            "}";

        std::string header_b64  = base64url_encode(header_json);
        std::string payload_b64 = base64url_encode(payload_json);
        std::string signing_input = header_b64 + "." + payload_b64;

        // Sign with ES256
        EVP_MD_CTX* ctx = EVP_MD_CTX_new();
        if (!ctx) { EVP_PKEY_free(pkey); throw std::runtime_error("EVP_MD_CTX_new failed"); }
        if (EVP_DigestSignInit(ctx, nullptr, EVP_sha256(), nullptr, pkey) <= 0) {
            EVP_MD_CTX_free(ctx); EVP_PKEY_free(pkey);
            throw std::runtime_error("EVP_DigestSignInit failed");
        }
        EVP_DigestSignUpdate(ctx, signing_input.c_str(), signing_input.size());
        size_t sig_len = 0;
        EVP_DigestSignFinal(ctx, nullptr, &sig_len);
        std::string sig(sig_len, '\0');
        EVP_DigestSignFinal(ctx, (unsigned char*)sig.data(), &sig_len);
        sig.resize(sig_len);
        EVP_MD_CTX_free(ctx);
        EVP_PKEY_free(pkey);

        std::string sig_b64 = base64url_encode(sig);
        return signing_input + "." + sig_b64;
    }

    std::string build_auth_url(const std::string& state,
                                const std::string& callback_url,
                                const std::string& nonce,
                                const std::string&) const override {
        std::map<std::string, std::string> p = {
            {"client_id",     client_id},
            {"redirect_uri",  callback_url},
            {"response_type", "code"},
            {"scope",         scopes},
            {"state",         state},
            {"response_mode", "form_post"},   // Apple posts back via form
        };
        if (!nonce.empty()) p["nonce"] = nonce;
        return "https://appleid.apple.com/auth/authorize?" + build_query(p);
    }

    std::string exchange_code(const std::string& code,
                               const std::string& callback_url,
                               const std::string&) const override {
        std::string client_secret = build_client_secret();
        auto resp = http_post_form("https://appleid.apple.com/auth/token", {
            {"code",          code},
            {"client_id",     client_id},
            {"client_secret", client_secret},
            {"redirect_uri",  callback_url},
            {"grant_type",    "authorization_code"},
        }, {"Accept: application/json"});
        auto j = nlohmann::json::parse(resp);
        if (!j.contains("access_token")) throw std::runtime_error("Apple token exchange failed: " + resp);
        // Return both tokens joined with a space so fetch_profile can access id_token
        std::string id_token = j.value("id_token", "");
        return j["access_token"].get<std::string>() + "|" + id_token;
    }

    SocialProfile fetch_profile(const std::string& combined_token,
                                 const std::string&) const override {
        // Parse access_token|id_token from exchange_code
        auto sep = combined_token.find('|');
        std::string id_token = (sep != std::string::npos)
            ? combined_token.substr(sep + 1) : "";

        // Decode id_token JWT payload (without verification for profile only)
        SocialProfile p;
        p.provider = "apple";
        if (!id_token.empty()) {
            auto dot1 = id_token.find('.');
            auto dot2 = id_token.find('.', dot1 + 1);
            if (dot1 != std::string::npos && dot2 != std::string::npos) {
                std::string payload_b64 = id_token.substr(dot1 + 1, dot2 - dot1 - 1);
                // Pad base64
                while (payload_b64.size() % 4) payload_b64 += "=";
                for (char& c : payload_b64) { if (c == '-') c = '+'; else if (c == '_') c = '/'; }
                std::vector<unsigned char> decoded(payload_b64.size());
                int len = EVP_DecodeBlock(decoded.data(),
                    (const unsigned char*)payload_b64.c_str(), (int)payload_b64.size());
                if (len > 0) {
                    std::string payload_json(decoded.begin(), decoded.begin() + len);
                    try {
                        auto j = nlohmann::json::parse(payload_json);
                        p.provider_user_id = j.value("sub",   "");
                        p.email            = j.value("email", "");
                        p.raw              = j;
                    } catch (...) {}
                }
            }
        }
        if (p.provider_user_id.empty()) throw std::runtime_error("Apple id_token missing sub");
        if (p.display_name.empty() && !p.email.empty()) {
            p.display_name = p.email.substr(0, p.email.find('@'));
        }
        return p;
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// Facebook / Meta
// ─────────────────────────────────────────────────────────────────────────────
struct FacebookProvider : public OAuthProvider {
    std::string app_id, app_secret, api_version, scopes;
    FacebookProvider(const LoginConfig& cfg) {
        name        = "facebook";
        app_id      = cfg.facebook_app_id;
        app_secret  = cfg.facebook_app_secret;
        api_version = cfg.facebook_api_version;
        scopes      = cfg.facebook_scopes;
    }

    std::string build_auth_url(const std::string& state,
                                const std::string& callback_url,
                                const std::string&, const std::string&) const override {
        return "https://www.facebook.com/" + api_version + "/dialog/oauth?" + build_query({
            {"client_id",     app_id},
            {"redirect_uri",  callback_url},
            {"response_type", "code"},
            {"scope",         scopes},
            {"state",         state},
        });
    }

    std::string exchange_code(const std::string& code,
                               const std::string& callback_url,
                               const std::string&) const override {
        auto resp = http_get("https://graph.facebook.com/" + api_version + "/oauth/access_token?"
            + build_query({
                {"client_id",     app_id},
                {"client_secret", app_secret},
                {"redirect_uri",  callback_url},
                {"code",          code},
            }));
        auto j = nlohmann::json::parse(resp);
        if (!j.contains("access_token")) throw std::runtime_error("Facebook token exchange failed: " + resp);
        return j["access_token"].get<std::string>();
    }

    SocialProfile fetch_profile(const std::string& access_token,
                                 const std::string&) const override {
        auto resp = http_get("https://graph.facebook.com/me?fields=id,name,email,picture.width(200)&"
            + build_query({{"access_token", access_token}}));
        auto j = nlohmann::json::parse(resp);
        SocialProfile p;
        p.provider         = "facebook";
        p.provider_user_id = j.value("id",   "");
        p.display_name     = j.value("name", "");
        p.email            = j.value("email","");
        if (j.contains("picture") && j["picture"].contains("data"))
            p.picture_url = j["picture"]["data"].value("url","");
        p.raw = j;
        if (p.provider_user_id.empty()) throw std::runtime_error("Facebook profile missing id");
        return p;
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// GitHub
// ─────────────────────────────────────────────────────────────────────────────
struct GitHubProvider : public OAuthProvider {
    std::string client_id, client_secret, scopes;
    GitHubProvider(const LoginConfig& cfg) {
        name          = "github";
        client_id     = cfg.github_client_id;
        client_secret = cfg.github_client_secret;
        scopes        = cfg.github_scopes;
    }

    std::string build_auth_url(const std::string& state,
                                const std::string& callback_url,
                                const std::string&, const std::string&) const override {
        return "https://github.com/login/oauth/authorize?" + build_query({
            {"client_id",    client_id},
            {"redirect_uri", callback_url},
            {"scope",        scopes},
            {"state",        state},
        });
    }

    std::string exchange_code(const std::string& code,
                               const std::string& callback_url,
                               const std::string&) const override {
        auto resp = http_post_form("https://github.com/login/oauth/access_token", {
            {"client_id",     client_id},
            {"client_secret", client_secret},
            {"code",          code},
            {"redirect_uri",  callback_url},
        }, {"Accept: application/json"});
        auto j = nlohmann::json::parse(resp);
        if (!j.contains("access_token")) throw std::runtime_error("GitHub token exchange failed: " + resp);
        return j["access_token"].get<std::string>();
    }

    SocialProfile fetch_profile(const std::string& access_token,
                                 const std::string&) const override {
        auto resp = http_get("https://api.github.com/user", {
            "Authorization: Bearer " + access_token,
            "Accept: application/vnd.github+json",
            "X-GitHub-Api-Version: 2022-11-28",
            "User-Agent: SchichtID/2.0",
        });
        auto j = nlohmann::json::parse(resp);
        SocialProfile p;
        p.provider         = "github";
        p.provider_user_id = std::to_string(j.value("id", 0));
        p.display_name     = j.value("name",       j.value("login",""));
        p.email            = j.value("email",      "");
        p.picture_url      = j.value("avatar_url", "");
        p.raw              = j;

        // GitHub may not return email in /user — fetch from /user/emails
        if (p.email.empty()) {
            try {
                auto eresp = http_get("https://api.github.com/user/emails", {
                    "Authorization: Bearer " + access_token,
                    "Accept: application/vnd.github+json",
                    "User-Agent: SchichtID/2.0",
                });
                auto emails = nlohmann::json::parse(eresp);
                for (auto& e : emails) {
                    if (e.value("primary", false) && e.value("verified", false)) {
                        p.email = e.value("email", "");
                        break;
                    }
                }
            } catch (...) {}
        }
        if (p.provider_user_id.empty() || p.provider_user_id == "0")
            throw std::runtime_error("GitHub profile missing id");
        return p;
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// Microsoft (Azure AD / Entra ID)
// ─────────────────────────────────────────────────────────────────────────────
struct MicrosoftProvider : public OAuthProvider {
    std::string client_id, client_secret, tenant_id, scopes;
    MicrosoftProvider(const LoginConfig& cfg) {
        name          = "microsoft";
        client_id     = cfg.microsoft_client_id;
        client_secret = cfg.microsoft_client_secret;
        tenant_id     = cfg.microsoft_tenant_id;
        scopes        = cfg.microsoft_scopes;
    }

    std::string build_auth_url(const std::string& state,
                                const std::string& callback_url,
                                const std::string& nonce,
                                const std::string&) const override {
        std::map<std::string, std::string> p = {
            {"client_id",     client_id},
            {"redirect_uri",  callback_url},
            {"response_type", "code"},
            {"scope",         scopes},
            {"state",         state},
            {"response_mode", "query"},
        };
        if (!nonce.empty()) p["nonce"] = nonce;
        return "https://login.microsoftonline.com/" + tenant_id + "/oauth2/v2.0/authorize?"
               + build_query(p);
    }

    std::string exchange_code(const std::string& code,
                               const std::string& callback_url,
                               const std::string&) const override {
        auto resp = http_post_form(
            "https://login.microsoftonline.com/" + tenant_id + "/oauth2/v2.0/token", {
            {"client_id",     client_id},
            {"client_secret", client_secret},
            {"code",          code},
            {"redirect_uri",  callback_url},
            {"grant_type",    "authorization_code"},
            {"scope",         scopes},
        });
        auto j = nlohmann::json::parse(resp);
        if (!j.contains("access_token")) throw std::runtime_error("Microsoft token exchange failed: " + resp);
        return j["access_token"].get<std::string>();
    }

    SocialProfile fetch_profile(const std::string& access_token,
                                 const std::string&) const override {
        auto resp = http_get("https://graph.microsoft.com/v1.0/me", {
            "Authorization: Bearer " + access_token,
            "Accept: application/json",
        });
        auto j = nlohmann::json::parse(resp);
        SocialProfile p;
        p.provider         = "microsoft";
        p.provider_user_id = j.value("id",                "");
        p.display_name     = j.value("displayName",       "");
        p.email            = j.value("mail",              j.value("userPrincipalName",""));
        p.raw              = j;
        if (p.provider_user_id.empty()) throw std::runtime_error("Microsoft profile missing id");
        return p;
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// Discord
// ─────────────────────────────────────────────────────────────────────────────
struct DiscordProvider : public OAuthProvider {
    std::string client_id, client_secret, scopes;
    DiscordProvider(const LoginConfig& cfg) {
        name          = "discord";
        client_id     = cfg.discord_client_id;
        client_secret = cfg.discord_client_secret;
        scopes        = cfg.discord_scopes;
    }

    std::string build_auth_url(const std::string& state,
                                const std::string& callback_url,
                                const std::string&, const std::string&) const override {
        return "https://discord.com/oauth2/authorize?" + build_query({
            {"client_id",     client_id},
            {"redirect_uri",  callback_url},
            {"response_type", "code"},
            {"scope",         scopes},
            {"state",         state},
        });
    }

    std::string exchange_code(const std::string& code,
                               const std::string& callback_url,
                               const std::string&) const override {
        auto resp = http_post_form("https://discord.com/api/oauth2/token", {
            {"client_id",     client_id},
            {"client_secret", client_secret},
            {"code",          code},
            {"redirect_uri",  callback_url},
            {"grant_type",    "authorization_code"},
        }, {"Accept: application/json"});
        auto j = nlohmann::json::parse(resp);
        if (!j.contains("access_token")) throw std::runtime_error("Discord token exchange failed: " + resp);
        return j["access_token"].get<std::string>();
    }

    SocialProfile fetch_profile(const std::string& access_token,
                                 const std::string&) const override {
        auto resp = http_get("https://discord.com/api/users/@me", {
            "Authorization: Bearer " + access_token,
        });
        auto j = nlohmann::json::parse(resp);
        SocialProfile p;
        p.provider         = "discord";
        p.provider_user_id = j.value("id",            "");
        p.display_name     = j.value("global_name",   j.value("username",""));
        p.email            = j.value("email",         "");
        if (!j.value("avatar","").empty())
            p.picture_url = "https://cdn.discordapp.com/avatars/"
                           + p.provider_user_id + "/" + j["avatar"].get<std::string>() + ".png";
        p.raw = j;
        if (p.provider_user_id.empty()) throw std::runtime_error("Discord profile missing id");
        return p;
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// LinkedIn
// ─────────────────────────────────────────────────────────────────────────────
struct LinkedInProvider : public OAuthProvider {
    std::string client_id, client_secret, scopes;
    LinkedInProvider(const LoginConfig& cfg) {
        name          = "linkedin";
        client_id     = cfg.linkedin_client_id;
        client_secret = cfg.linkedin_client_secret;
        scopes        = cfg.linkedin_scopes;
    }

    std::string build_auth_url(const std::string& state,
                                const std::string& callback_url,
                                const std::string&, const std::string&) const override {
        return "https://www.linkedin.com/oauth/v2/authorization?" + build_query({
            {"client_id",     client_id},
            {"redirect_uri",  callback_url},
            {"response_type", "code"},
            {"scope",         scopes},
            {"state",         state},
        });
    }

    std::string exchange_code(const std::string& code,
                               const std::string& callback_url,
                               const std::string&) const override {
        auto resp = http_post_form("https://www.linkedin.com/oauth/v2/accessToken", {
            {"grant_type",    "authorization_code"},
            {"code",          code},
            {"redirect_uri",  callback_url},
            {"client_id",     client_id},
            {"client_secret", client_secret},
        }, {"Content-Type: application/x-www-form-urlencoded"});
        auto j = nlohmann::json::parse(resp);
        if (!j.contains("access_token")) throw std::runtime_error("LinkedIn token exchange failed: " + resp);
        return j["access_token"].get<std::string>();
    }

    SocialProfile fetch_profile(const std::string& access_token,
                                 const std::string&) const override {
        // LinkedIn OpenID Connect userinfo endpoint
        auto resp = http_get("https://api.linkedin.com/v2/userinfo", {
            "Authorization: Bearer " + access_token,
        });
        auto j = nlohmann::json::parse(resp);
        SocialProfile p;
        p.provider         = "linkedin";
        p.provider_user_id = j.value("sub",     "");
        p.display_name     = j.value("name",    "");
        p.email            = j.value("email",   "");
        p.picture_url      = j.value("picture", "");
        p.locale           = j.value("locale",  "en");
        p.raw              = j;
        if (p.provider_user_id.empty()) throw std::runtime_error("LinkedIn profile missing sub");
        return p;
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// Twitter / X (OAuth 2.0 with PKCE)
// ─────────────────────────────────────────────────────────────────────────────
struct TwitterProvider : public OAuthProvider {
    std::string client_id, client_secret, scopes;
    TwitterProvider(const LoginConfig& cfg) {
        name          = "twitter";
        client_id     = cfg.twitter_client_id;
        client_secret = cfg.twitter_client_secret;
        scopes        = cfg.twitter_scopes;
    }

    // Generate code_challenge from code_verifier (S256)
    static std::string make_code_challenge(const std::string& verifier) {
        unsigned char hash[32];
        unsigned int hash_len = 32;
        HMAC(EVP_sha256(), verifier.c_str(), (int)verifier.size(),
             (const unsigned char*)verifier.c_str(), verifier.size(), hash, &hash_len);
        // Actually use SHA256 directly, not HMAC
        EVP_MD_CTX* ctx = EVP_MD_CTX_new();
        EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);
        EVP_DigestUpdate(ctx, verifier.c_str(), verifier.size());
        EVP_DigestFinal_ex(ctx, hash, &hash_len);
        EVP_MD_CTX_free(ctx);
        std::string raw(hash, hash + hash_len);
        return base64url_encode(raw);
    }

    std::string build_auth_url(const std::string& state,
                                const std::string& callback_url,
                                const std::string&,
                                const std::string& code_verifier) const override {
        std::string challenge = code_verifier.empty() ? "" : make_code_challenge(code_verifier);
        std::map<std::string, std::string> p = {
            {"client_id",     client_id},
            {"redirect_uri",  callback_url},
            {"response_type", "code"},
            {"scope",         scopes},
            {"state",         state},
        };
        if (!challenge.empty()) {
            p["code_challenge"]        = challenge;
            p["code_challenge_method"] = "S256";
        }
        return "https://twitter.com/i/oauth2/authorize?" + build_query(p);
    }

    std::string exchange_code(const std::string& code,
                               const std::string& callback_url,
                               const std::string& code_verifier) const override {
        std::map<std::string, std::string> fields = {
            {"code",          code},
            {"grant_type",    "authorization_code"},
            {"client_id",     client_id},
            {"redirect_uri",  callback_url},
        };
        if (!code_verifier.empty()) fields["code_verifier"] = code_verifier;

        // Twitter needs Basic auth for confidential clients
        std::string auth_header = "Basic " + base64url_encode(client_id + ":" + client_secret);
        auto resp = http_post_form("https://api.twitter.com/2/oauth2/token",
                                    fields,
                                    {"Authorization: " + auth_header, "Accept: application/json"});
        auto j = nlohmann::json::parse(resp);
        if (!j.contains("access_token")) throw std::runtime_error("Twitter token exchange failed: " + resp);
        return j["access_token"].get<std::string>();
    }

    SocialProfile fetch_profile(const std::string& access_token,
                                 const std::string&) const override {
        auto resp = http_get(
            "https://api.twitter.com/2/users/me?user.fields=id,name,username,profile_image_url",
            {"Authorization: Bearer " + access_token});
        auto j = nlohmann::json::parse(resp);
        auto& data = j.contains("data") ? j["data"] : j;
        SocialProfile p;
        p.provider         = "twitter";
        p.provider_user_id = data.value("id",                "");
        p.display_name     = data.value("name",              data.value("username",""));
        p.picture_url      = data.value("profile_image_url", "");
        p.raw              = j;
        if (p.provider_user_id.empty()) throw std::runtime_error("Twitter profile missing id");
        return p;
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// Slack
// ─────────────────────────────────────────────────────────────────────────────
struct SlackProvider : public OAuthProvider {
    std::string client_id, client_secret, scopes;
    SlackProvider(const LoginConfig& cfg) {
        name          = "slack";
        client_id     = cfg.slack_client_id;
        client_secret = cfg.slack_client_secret;
        scopes        = cfg.slack_scopes;
    }

    std::string build_auth_url(const std::string& state,
                                const std::string& callback_url,
                                const std::string&, const std::string&) const override {
        return "https://slack.com/openid/connect/authorize?" + build_query({
            {"client_id",     client_id},
            {"redirect_uri",  callback_url},
            {"response_type", "code"},
            {"scope",         scopes},
            {"state",         state},
        });
    }

    std::string exchange_code(const std::string& code,
                               const std::string& callback_url,
                               const std::string&) const override {
        auto resp = http_post_form("https://slack.com/api/openid.connect.token", {
            {"client_id",     client_id},
            {"client_secret", client_secret},
            {"code",          code},
            {"redirect_uri",  callback_url},
            {"grant_type",    "authorization_code"},
        }, {"Accept: application/json"});
        auto j = nlohmann::json::parse(resp);
        if (!j.value("ok", false)) throw std::runtime_error("Slack token exchange failed: " + resp);
        return j["access_token"].get<std::string>();
    }

    SocialProfile fetch_profile(const std::string& access_token,
                                 const std::string&) const override {
        auto resp = http_get("https://slack.com/api/openid.connect.userInfo", {
            "Authorization: Bearer " + access_token,
        });
        auto j = nlohmann::json::parse(resp);
        SocialProfile p;
        p.provider         = "slack";
        p.provider_user_id = j.value("sub",         "");
        p.display_name     = j.value("name",         "");
        p.email            = j.value("email",        "");
        p.picture_url      = j.value("picture",      "");
        p.raw              = j;
        if (p.provider_user_id.empty()) throw std::runtime_error("Slack profile missing sub");
        return p;
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// Provider factory — create provider by name
// ─────────────────────────────────────────────────────────────────────────────
inline std::unique_ptr<OAuthProvider> make_provider(const std::string& name,
                                                      const LoginConfig& cfg) {
    if (name == "google")    return std::make_unique<GoogleProvider>(cfg);
    if (name == "apple")     return std::make_unique<AppleProvider>(cfg);
    if (name == "facebook")  return std::make_unique<FacebookProvider>(cfg);
    if (name == "github")    return std::make_unique<GitHubProvider>(cfg);
    if (name == "microsoft") return std::make_unique<MicrosoftProvider>(cfg);
    if (name == "discord")   return std::make_unique<DiscordProvider>(cfg);
    if (name == "linkedin")  return std::make_unique<LinkedInProvider>(cfg);
    if (name == "twitter")   return std::make_unique<TwitterProvider>(cfg);
    if (name == "slack")     return std::make_unique<SlackProvider>(cfg);
    throw std::runtime_error("Unknown provider: " + name);
}

// Check if a provider is enabled in config
inline bool is_provider_enabled(const std::string& name, const LoginConfig& cfg) {
    if (name == "google")    return cfg.google_enabled    && !cfg.google_client_id.empty();
    if (name == "apple")     return cfg.apple_enabled     && !cfg.apple_client_id.empty();
    if (name == "facebook")  return cfg.facebook_enabled  && !cfg.facebook_app_id.empty();
    if (name == "github")    return cfg.github_enabled    && !cfg.github_client_id.empty();
    if (name == "microsoft") return cfg.microsoft_enabled && !cfg.microsoft_client_id.empty();
    if (name == "discord")   return cfg.discord_enabled   && !cfg.discord_client_id.empty();
    if (name == "linkedin")  return cfg.linkedin_enabled  && !cfg.linkedin_client_id.empty();
    if (name == "twitter")   return cfg.twitter_enabled   && !cfg.twitter_client_id.empty();
    if (name == "slack")     return cfg.slack_enabled     && !cfg.slack_client_id.empty();
    if (name == "whatsapp")  return cfg.whatsapp_enabled;
    return false;
}

// All known provider names
static const std::vector<std::string> ALL_PROVIDERS = {
    "google","apple","facebook","github","microsoft",
    "discord","linkedin","twitter","slack"
};

// Get list of enabled provider names
inline std::vector<std::string> enabled_providers(const LoginConfig& cfg) {
    std::vector<std::string> out;
    for (auto& p : ALL_PROVIDERS)
        if (is_provider_enabled(p, cfg)) out.push_back(p);
    if (cfg.whatsapp_enabled) out.push_back("whatsapp");
    return out;
}

} // namespace schichtid
