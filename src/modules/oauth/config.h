#pragma once
#include <cstdlib>
#include <string>

namespace schichtid {

struct OAuthDbConfig {
    std::string name{"schichtid"};
    std::string user{"schichtid"};
    std::string pass{"schichtid_pass"};
    std::string host{"127.0.0.1"};
    int port{5432};
    std::string sslmode{"disable"};
};

struct OAuthConfig {
    int oauth_port{18084};

    OAuthDbConfig db;

    // JWT
    std::string jwt_issuer{"https://id.theschicht.com"};
    std::string jwt_secret{"CHANGE_ME"};

    // OAuth defaults
    int auth_code_ttl_seconds{600};
    int access_token_ttl_seconds{900};
    int refresh_token_ttl_days{30};
    int device_code_ttl_seconds{1800};
    int device_code_interval{5};

    // Base URL for consent/login redirects
    std::string base_url{"https://login.theschicht.com"};

    // CORS
    std::string cors_origins{"https://theschicht.com,https://login.theschicht.com"};
    bool cors_credentials{true};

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

    static OAuthConfig fromEnvOrDefaults() {
        OAuthConfig c;

        c.oauth_port = env_i("SCHICHTID_OAUTH_PORT", c.oauth_port);

        c.db.host = env("SCHICHTID_DB_HOST", c.db.host);
        c.db.port = env_i("SCHICHTID_DB_PORT", c.db.port);
        c.db.name = env("SCHICHTID_DB_NAME", c.db.name);
        c.db.user = env("SCHICHTID_DB_USER", c.db.user);
        c.db.pass = env("SCHICHTID_DB_PASS", c.db.pass);
        c.db.sslmode = env("SCHICHTID_DB_SSLMODE", c.db.sslmode);

        c.jwt_issuer = env("SCHICHTID_TOKEN_ISSUER", c.jwt_issuer);
        c.jwt_secret = env("SCHICHTID_JWT_SECRET", c.jwt_secret);

        c.auth_code_ttl_seconds = env_i("SCHICHTID_OAUTH_CODE_TTL", c.auth_code_ttl_seconds);
        c.access_token_ttl_seconds = env_i("SCHICHTID_ACCESS_TOKEN_TTL", c.access_token_ttl_seconds);
        c.refresh_token_ttl_days = env_i("SCHICHTID_REFRESH_TOKEN_TTL_DAYS", c.refresh_token_ttl_days);
        c.device_code_ttl_seconds = env_i("SCHICHTID_DEVICE_CODE_TTL", c.device_code_ttl_seconds);

        c.base_url = env("SCHICHTID_BASE_URL", c.base_url);
        c.cors_origins = env("SCHICHTID_CORS_ORIGINS", c.cors_origins);
        c.cors_credentials = env_b("SCHICHTID_CORS_CREDENTIALS", true);

        return c;
    }
};

} // namespace schichtid
