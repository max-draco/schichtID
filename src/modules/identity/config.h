#pragma once
#include <cstdlib>
#include <string>

namespace schichtid {

struct IdentityDbConfig {
    std::string name{"schichtid"};
    std::string user{"schichtid"};
    std::string pass{"schichtid_pass"};
    std::string host{"127.0.0.1"};
    int port{5432};
    std::string sslmode{"disable"};
};

struct IdentityConfig {
    int identity_port{18082};

    IdentityDbConfig db;

    // JWT verification (to validate incoming access tokens)
    std::string jwt_issuer{"https://id.theschicht.com"};
    std::string jwt_secret{"CHANGE_ME"};

    // Pagination defaults
    int default_page_size{20};
    int max_page_size{100};

    // CORS
    std::string cors_origins{"https://theschicht.com,https://login.theschicht.com"};
    bool cors_credentials{true};

    // Audit service URL (fire-and-forget)
    std::string audit_base_url{"http://127.0.0.1:18086"};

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

    static IdentityConfig fromEnvOrDefaults() {
        IdentityConfig c;

        c.identity_port = env_i("SCHICHTID_IDENTITY_PORT", c.identity_port);

        c.db.host = env("SCHICHTID_DB_HOST", c.db.host);
        c.db.port = env_i("SCHICHTID_DB_PORT", c.db.port);
        c.db.name = env("SCHICHTID_DB_NAME", c.db.name);
        c.db.user = env("SCHICHTID_DB_USER", c.db.user);
        c.db.pass = env("SCHICHTID_DB_PASS", c.db.pass);
        c.db.sslmode = env("SCHICHTID_DB_SSLMODE", c.db.sslmode);

        c.jwt_issuer = env("SCHICHTID_TOKEN_ISSUER", c.jwt_issuer);
        c.jwt_secret = env("SCHICHTID_JWT_SECRET", c.jwt_secret);

        c.default_page_size = env_i("SCHICHTID_DEFAULT_PAGE_SIZE", c.default_page_size);
        c.max_page_size = env_i("SCHICHTID_MAX_PAGE_SIZE", c.max_page_size);

        c.cors_origins = env("SCHICHTID_CORS_ORIGINS", c.cors_origins);
        c.cors_credentials = env_b("SCHICHTID_CORS_CREDENTIALS", true);

        c.audit_base_url = env("SCHICHTID_AUDIT_BASE_URL", c.audit_base_url);

        return c;
    }
};

} // namespace schichtid
