#pragma once
#include <cstdlib>
#include <string>

namespace schichtid {

struct DbConfig {
    std::string name{"schichtid"};
    std::string user{"schichtid"};
    std::string pass{"schichtid_pass"};
    std::string host{"127.0.0.1"};
    int port{5432};
    std::string sslmode{"disable"};
};

struct AuthConfig {
    int auth_port{18081};

    DbConfig db;

    // cookies
    std::string cookie_name{"schichtid_session"};
    std::string cookie_domain{".theschicht.com"};
    std::string cookie_same_site{"Lax"};
    bool cookie_secure{true};
    bool cookie_http_only{true};
    int session_ttl_seconds{1209600};

    // behavior
    bool auto_register{true};
    int challenge_ttl_seconds{600};
    int max_otp_attempts{5};

    // security
    std::string jwt_issuer{"https://id.theschicht.com"};
    std::string jwt_secret{"CHANGE_ME"}; // for HS256 only; prefer EdDSA later
    int access_token_ttl{900};

    // mail microservice
    std::string mail_base_url{"http://127.0.0.1:18087"};

    // cors
    std::string cors_origins{"https://theschicht.com,https://login.theschicht.com"};
    bool cors_credentials{true};

    // WhatsApp via Meta Cloud API
    std::string meta_whatsapp_token{""};
    std::string meta_whatsapp_phone_id{""};
    std::string meta_whatsapp_api_version{"v19.0"};
    std::string meta_whatsapp_otp_template{"schichtid_otp"};
    bool whatsapp_enabled{false};

    // Login UI service base URL (for redirect after social login)
    std::string login_base_url{"https://login.theschicht.com"};
    std::string base_url{"https://id.theschicht.com"};

    static std::string env(const char* k, const std::string& def="") {
        const char* v = std::getenv(k);
        return v ? std::string(v) : def;
    }
    static int env_i(const char* k, int def) {
        const char* v = std::getenv(k);
        return v ? std::stoi(v) : def;
    }
    static bool env_b(const char* k, bool def) {
        const char* v = std::getenv(k);
        if (!v) return def;
        return std::string(v) == "1" || std::string(v) == "true";
    }

    static AuthConfig fromEnvOrDefaults() {
        AuthConfig c;

        c.auth_port = env_i("SCHICHTID_AUTH_PORT", c.auth_port);

        c.db.host = env("SCHICHTID_DB_HOST", c.db.host);
        c.db.port = env_i("SCHICHTID_DB_PORT", c.db.port);
        c.db.name = env("SCHICHTID_DB_NAME", c.db.name);
        c.db.user = env("SCHICHTID_DB_USER", c.db.user);
        c.db.pass = env("SCHICHTID_DB_PASS", c.db.pass);
        c.db.sslmode = env("SCHICHTID_DB_SSLMODE", c.db.sslmode);

        c.cookie_name = env("SCHICHTID_SESSION_COOKIE_NAME", c.cookie_name);
        c.cookie_domain = env("COOKIE_DOMAIN", c.cookie_domain);
        c.cookie_same_site = env("SCHICHTID_COOKIE_SAMESITE", c.cookie_same_site);
        c.cookie_secure = env_b("SCHICHTID_COOKIE_SECURE", true);
        c.cookie_http_only = env_b("SCHICHTID_COOKIE_HTTP_ONLY", true);
        c.session_ttl_seconds = env_i("SCHICHTID_SESSION_TTL_SECONDS", c.session_ttl_seconds);

        c.auto_register = env_b("SCHICHTID_AUTO_REGISTER", true);
        c.challenge_ttl_seconds = env_i("SCHICHTID_CHALLENGE_TTL_SECONDS", c.challenge_ttl_seconds);
        c.max_otp_attempts = env_i("SCHICHTID_CHALLENGE_MAX_ATTEMPTS", c.max_otp_attempts);

        c.jwt_issuer = env("SCHICHTID_TOKEN_ISSUER", c.jwt_issuer);
        c.jwt_secret = env("SCHICHTID_JWT_SECRET", c.jwt_secret);
        c.access_token_ttl = env_i("SCHICHTID_ACCESS_TOKEN_TTL", c.access_token_ttl);

        c.mail_base_url = env("SCHICHTID_MAIL_BASE_URL", c.mail_base_url);

        c.cors_origins = env("SCHICHTID_CORS_ORIGINS", c.cors_origins);
        c.cors_credentials = env_b("SCHICHTID_CORS_CREDENTIALS", true);

        c.whatsapp_enabled = env_b("SCHICHTID_WHATSAPP_ENABLED", false);
        c.meta_whatsapp_token = env("SCHICHTID_META_WHATSAPP_TOKEN", "");
        c.meta_whatsapp_phone_id = env("SCHICHTID_META_WHATSAPP_PHONE_ID", "");
        c.meta_whatsapp_api_version = env("SCHICHTID_META_WHATSAPP_API_VERSION", "v19.0");
        c.meta_whatsapp_otp_template = env("SCHICHTID_META_WHATSAPP_OTP_TEMPLATE", "schichtid_otp");

        c.login_base_url = env("PUBLIC_LOGIN_URL", c.login_base_url);
        c.base_url = env("BASE_URL", c.base_url);

        return c;
    }
};

} // namespace schichtid
