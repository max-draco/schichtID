#pragma once
#include <cstdlib>
#include <string>

namespace schichtid {

struct KeysDbConfig {
    std::string name{"schichtid"};
    std::string user{"schichtid"};
    std::string pass{"schichtid_pass"};
    std::string host{"127.0.0.1"};
    int port{5432};
    std::string sslmode{"disable"};
};

struct KeysConfig {
    int keys_port{18085};

    KeysDbConfig db;

    // JWT verification (admin ops)
    std::string jwt_issuer{"https://id.theschicht.com"};
    std::string jwt_secret{"CHANGE_ME"};

    // Key rotation settings
    int default_key_lifetime_days{90};
    std::string default_algorithm{"ES256"}; // ES256 or EdDSA

    // Master encryption key for private key storage (hex AES-256)
    std::string master_key{"0000000000000000000000000000000000000000000000000000000000000000"};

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

    static KeysConfig fromEnvOrDefaults() {
        KeysConfig c;

        c.keys_port = env_i("SCHICHTID_KEYS_PORT", c.keys_port);

        c.db.host = env("SCHICHTID_DB_HOST", c.db.host);
        c.db.port = env_i("SCHICHTID_DB_PORT", c.db.port);
        c.db.name = env("SCHICHTID_DB_NAME", c.db.name);
        c.db.user = env("SCHICHTID_DB_USER", c.db.user);
        c.db.pass = env("SCHICHTID_DB_PASS", c.db.pass);
        c.db.sslmode = env("SCHICHTID_DB_SSLMODE", c.db.sslmode);

        c.jwt_issuer = env("SCHICHTID_TOKEN_ISSUER", c.jwt_issuer);
        c.jwt_secret = env("SCHICHTID_JWT_SECRET", c.jwt_secret);

        c.default_key_lifetime_days = env_i("SCHICHTID_KEY_LIFETIME_DAYS", c.default_key_lifetime_days);
        c.default_algorithm = env("SCHICHTID_KEY_ALGORITHM", c.default_algorithm);
        c.master_key = env("SCHICHTID_KEYS_MASTER_KEY", c.master_key);

        c.cors_origins = env("SCHICHTID_CORS_ORIGINS", c.cors_origins);
        c.cors_credentials = env_b("SCHICHTID_CORS_CREDENTIALS", true);

        return c;
    }
};

} // namespace schichtid
