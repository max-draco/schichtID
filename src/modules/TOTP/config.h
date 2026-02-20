#pragma once
#include <cstdlib>
#include <string>

namespace schichtid {

struct TotpDbConfig {
    std::string name{"schichtid"};
    std::string user{"schichtid"};
    std::string pass{"schichtid_pass"};
    std::string host{"127.0.0.1"};
    int port{5432};
    std::string sslmode{"disable"};
};

struct TotpConfig {
    int totp_port{18083};

    TotpDbConfig db;

    // JWT verification
    std::string jwt_issuer{"https://id.theschicht.com"};
    std::string jwt_secret{"CHANGE_ME"};

    // TOTP settings
    int totp_digits{6};
    int totp_period{30};
    int totp_skew{1};           // allow +/- 1 time step
    int recovery_code_count{8}; // number of recovery codes generated
    std::string issuer_name{"SchichtID"};

    // Encryption key for TOTP secrets at rest (hex-encoded AES-256 key)
    std::string secret_encryption_key{"0000000000000000000000000000000000000000000000000000000000000000"};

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

    static TotpConfig fromEnvOrDefaults() {
        TotpConfig c;

        c.totp_port = env_i("SCHICHTID_TOTP_PORT", c.totp_port);

        c.db.host = env("SCHICHTID_DB_HOST", c.db.host);
        c.db.port = env_i("SCHICHTID_DB_PORT", c.db.port);
        c.db.name = env("SCHICHTID_DB_NAME", c.db.name);
        c.db.user = env("SCHICHTID_DB_USER", c.db.user);
        c.db.pass = env("SCHICHTID_DB_PASS", c.db.pass);
        c.db.sslmode = env("SCHICHTID_DB_SSLMODE", c.db.sslmode);

        c.jwt_issuer = env("SCHICHTID_TOKEN_ISSUER", c.jwt_issuer);
        c.jwt_secret = env("SCHICHTID_JWT_SECRET", c.jwt_secret);

        c.totp_digits = env_i("SCHICHTID_TOTP_DIGITS", c.totp_digits);
        c.totp_period = env_i("SCHICHTID_TOTP_PERIOD", c.totp_period);
        c.totp_skew = env_i("SCHICHTID_TOTP_SKEW", c.totp_skew);
        c.recovery_code_count = env_i("SCHICHTID_TOTP_RECOVERY_COUNT", c.recovery_code_count);
        c.issuer_name = env("SCHICHTID_TOTP_ISSUER_NAME", c.issuer_name);
        c.secret_encryption_key = env("SCHICHTID_TOTP_ENCRYPTION_KEY", c.secret_encryption_key);

        c.cors_origins = env("SCHICHTID_CORS_ORIGINS", c.cors_origins);
        c.cors_credentials = env_b("SCHICHTID_CORS_CREDENTIALS", true);

        return c;
    }
};

} // namespace schichtid
