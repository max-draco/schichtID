#pragma once
#include <ctime>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>

#include <pqxx/pqxx>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <openssl/evp.h>

#include "../../../includes/libs/json.hpp"
#include <jwt-cpp/jwt.h>

#include "../config.h"
#include "../../../includes/wsDbConfig/wsDbConfig.h"
#include "../../Auth/util/crypto.h"

namespace schichtid {

struct TotpApiOut {
    int code{0};
    std::string message;
    nlohmann::json resource = nlohmann::json::object();
};

class TotpService {
public:
    TotpService(wsDbConfig& db, const TotpConfig& cfg) : db_(db), cfg_(cfg) {}

    std::string verify_token(const std::string& bearer) {
        try {
            std::string token = bearer;
            if (token.rfind("Bearer ", 0) == 0) token = token.substr(7);
            if (token.empty()) return "";

            auto decoded = jwt::decode(token);
            auto verifier = jwt::verify()
                .allow_algorithm(jwt::algorithm::hs256{cfg_.jwt_secret})
                .with_issuer(cfg_.jwt_issuer);
            verifier.verify(decoded);

            return decoded.get_subject();
        } catch (...) {
            return "";
        }
    }

    // =========================
    // GET /v1/totp/status
    // =========================
    TotpApiOut get_status(const std::string& user_id) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "SELECT enabled, created_at, enabled_at FROM mfa_totp WHERE user_id=$1",
                user_id
            );
            w.commit();

            if (r.empty()) {
                return {1, "ok", {{"enrolled", false}, {"enabled", false}}};
            }

            return {1, "ok", {
                {"enrolled", true},
                {"enabled", r[0][0].as<bool>()},
                {"created_at", std::string(r[0][1].c_str())},
                {"enabled_at", r[0][2].is_null() ? "" : std::string(r[0][2].c_str())}
            }};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/totp/enroll
    // Returns secret + provisioning URI (user must confirm with verify)
    // =========================
    TotpApiOut enroll(const std::string& user_id) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());

            // Check if already enrolled
            auto existing = w.exec_params(
                "SELECT enabled FROM mfa_totp WHERE user_id=$1", user_id
            );
            if (!existing.empty() && existing[0][0].as<bool>()) {
                return {0, "totp already enabled; disable first to re-enroll"};
            }

            // Generate 20-byte secret
            unsigned char secret_raw[20];
            RAND_bytes(secret_raw, 20);

            std::string secret_b32 = base32_encode(secret_raw, 20);

            // Get user email for provisioning URI
            auto u = w.exec_params("SELECT email FROM users WHERE id=$1", user_id);
            std::string account = u.empty() ? user_id :
                (u[0][0].is_null() ? user_id : std::string(u[0][0].c_str()));

            // Encrypt secret for storage
            std::string encrypted = encrypt_secret(secret_b32);

            // Upsert
            w.exec_params(
                "INSERT INTO mfa_totp (user_id, secret_enc, enabled, created_at) "
                "VALUES ($1, $2::bytea, false, now()) "
                "ON CONFLICT (user_id) DO UPDATE SET secret_enc=$2::bytea, enabled=false, created_at=now(), enabled_at=NULL",
                user_id, "\\x" + hex_encode(encrypted)
            );
            w.commit();

            std::string uri = "otpauth://totp/" + cfg_.issuer_name + ":" + account +
                              "?secret=" + secret_b32 +
                              "&issuer=" + cfg_.issuer_name +
                              "&digits=" + std::to_string(cfg_.totp_digits) +
                              "&period=" + std::to_string(cfg_.totp_period);

            return {1, "enrolled", {
                {"secret", secret_b32},
                {"provisioning_uri", uri},
                {"digits", cfg_.totp_digits},
                {"period", cfg_.totp_period}
            }};
        } catch (const std::exception& e) {
            return {0, std::string("enroll failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/totp/verify
    // Verifies a TOTP code. If not yet enabled, this confirms enrollment.
    // =========================
    TotpApiOut verify(const std::string& user_id, const std::string& code) {
        if (user_id.empty()) return {0, "unauthorized"};
        if (code.empty()) return {0, "code required"};

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "SELECT secret_enc, enabled FROM mfa_totp WHERE user_id=$1", user_id
            );
            if (r.empty()) return {0, "not enrolled"};

            std::string encrypted_hex = std::string(r[0][0].c_str());
            bool enabled = r[0][1].as<bool>();

            std::string secret_b32 = decrypt_secret(hex_decode(encrypted_hex));

            if (!verify_totp_code(secret_b32, code)) {
                return {0, "invalid code"};
            }

            nlohmann::json res_resource = nlohmann::json::object();
            res_resource["valid"] = true;

            // If not yet enabled, enable now and generate recovery codes
            if (!enabled) {
                w.exec_params(
                    "UPDATE mfa_totp SET enabled=true, enabled_at=now() WHERE user_id=$1",
                    user_id
                );

                // Generate recovery codes
                std::vector<std::string> recovery_codes;
                for (int i = 0; i < cfg_.recovery_code_count; i++) {
                    std::string rc = random_numeric_code(4) + "-" + random_numeric_code(4);
                    recovery_codes.push_back(rc);
                    w.exec_params(
                        "INSERT INTO totp_recovery_codes (user_id, code_hash) VALUES ($1, $2)",
                        user_id, sha256_hex(rc)
                    );
                }

                res_resource["enabled"] = true;
                res_resource["recovery_codes"] = recovery_codes;
            }

            w.commit();
            return {1, "verified", res_resource};
        } catch (const std::exception& e) {
            return {0, std::string("verify failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/totp/verify-recovery
    // =========================
    TotpApiOut verify_recovery(const std::string& user_id, const std::string& code) {
        if (user_id.empty()) return {0, "unauthorized"};
        if (code.empty()) return {0, "code required"};

        try {
            std::string code_hash = sha256_hex(code);
            pqxx::work w(db_.conn());

            auto r = w.exec_params(
                "SELECT id FROM totp_recovery_codes "
                "WHERE user_id=$1 AND code_hash=$2 AND used_at IS NULL",
                user_id, code_hash
            );

            if (r.empty()) return {0, "invalid recovery code"};

            w.exec_params(
                "UPDATE totp_recovery_codes SET used_at=now() WHERE id=$1",
                r[0][0].c_str()
            );
            w.commit();

            return {1, "recovery code accepted", {{"valid", true}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/totp/disable
    // =========================
    TotpApiOut disable(const std::string& user_id, const std::string& code) {
        if (user_id.empty()) return {0, "unauthorized"};

        // Verify current code before disabling
        auto v = verify(user_id, code);
        if (v.code != 1) return {0, "must provide valid totp code to disable"};

        try {
            pqxx::work w(db_.conn());
            w.exec_params("DELETE FROM totp_recovery_codes WHERE user_id=$1", user_id);
            w.exec_params("DELETE FROM mfa_totp WHERE user_id=$1", user_id);
            w.commit();

            return {1, "totp disabled"};
        } catch (const std::exception& e) {
            return {0, std::string("disable failed: ") + e.what()};
        }
    }

    // =========================
    // GET /v1/totp/recovery-codes-remaining
    // =========================
    TotpApiOut recovery_codes_remaining(const std::string& user_id) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "SELECT count(*) FROM totp_recovery_codes "
                "WHERE user_id=$1 AND used_at IS NULL",
                user_id
            );
            w.commit();

            return {1, "ok", {{"remaining", r[0][0].as<int>()}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/totp/regenerate-recovery
    // =========================
    TotpApiOut regenerate_recovery(const std::string& user_id, const std::string& code) {
        if (user_id.empty()) return {0, "unauthorized"};

        auto v = verify(user_id, code);
        if (v.code != 1) return {0, "must provide valid totp code"};

        try {
            pqxx::work w(db_.conn());
            w.exec_params("DELETE FROM totp_recovery_codes WHERE user_id=$1", user_id);

            std::vector<std::string> recovery_codes;
            for (int i = 0; i < cfg_.recovery_code_count; i++) {
                std::string rc = random_numeric_code(4) + "-" + random_numeric_code(4);
                recovery_codes.push_back(rc);
                w.exec_params(
                    "INSERT INTO totp_recovery_codes (user_id, code_hash) VALUES ($1, $2)",
                    user_id, sha256_hex(rc)
                );
            }
            w.commit();

            return {1, "recovery codes regenerated", {{"recovery_codes", recovery_codes}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

private:
    wsDbConfig& db_;
    const TotpConfig& cfg_;

    // TOTP generation/verification (RFC 6238)
    bool verify_totp_code(const std::string& secret_b32, const std::string& code) {
        std::vector<unsigned char> key = base32_decode(secret_b32);
        long long now = (long long)std::time(nullptr);
        long long time_step = now / cfg_.totp_period;

        for (int i = -cfg_.totp_skew; i <= cfg_.totp_skew; i++) {
            std::string generated = generate_totp(key, time_step + i);
            if (generated == code) return true;
        }
        return false;
    }

    std::string generate_totp(const std::vector<unsigned char>& key, long long counter) {
        unsigned char msg[8];
        for (int i = 7; i >= 0; i--) {
            msg[i] = (unsigned char)(counter & 0xff);
            counter >>= 8;
        }

        unsigned char hash[EVP_MAX_MD_SIZE];
        unsigned int hash_len = 0;
        HMAC(EVP_sha1(), key.data(), (int)key.size(), msg, 8, hash, &hash_len);

        int offset = hash[hash_len - 1] & 0x0f;
        int binary = ((hash[offset] & 0x7f) << 24) |
                     ((hash[offset+1] & 0xff) << 16) |
                     ((hash[offset+2] & 0xff) << 8) |
                     (hash[offset+3] & 0xff);

        int otp = binary % (int)std::pow(10, cfg_.totp_digits);

        std::string result = std::to_string(otp);
        while ((int)result.size() < cfg_.totp_digits) result = "0" + result;
        return result;
    }

    // Base32 encode/decode
    static std::string base32_encode(const unsigned char* data, size_t len) {
        static const char* b32 = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
        std::string result;
        int buffer = 0, bits = 0;
        for (size_t i = 0; i < len; i++) {
            buffer = (buffer << 8) | data[i];
            bits += 8;
            while (bits >= 5) {
                bits -= 5;
                result += b32[(buffer >> bits) & 0x1f];
            }
        }
        if (bits > 0) {
            result += b32[(buffer << (5 - bits)) & 0x1f];
        }
        return result;
    }

    static std::vector<unsigned char> base32_decode(const std::string& encoded) {
        std::vector<unsigned char> result;
        int buffer = 0, bits = 0;
        for (char c : encoded) {
            int val = -1;
            if (c >= 'A' && c <= 'Z') val = c - 'A';
            else if (c >= 'a' && c <= 'z') val = c - 'a';
            else if (c >= '2' && c <= '7') val = c - '2' + 26;
            else continue; // skip padding

            buffer = (buffer << 5) | val;
            bits += 5;
            if (bits >= 8) {
                bits -= 8;
                result.push_back((unsigned char)((buffer >> bits) & 0xff));
            }
        }
        return result;
    }

    // Simple hex encode/decode
    static std::string hex_encode(const std::string& data) {
        std::string result;
        for (unsigned char c : data) {
            char buf[3];
            snprintf(buf, sizeof(buf), "%02x", c);
            result += buf;
        }
        return result;
    }

    static std::string hex_decode(const std::string& hex) {
        std::string result;
        // Skip "\\x" prefix if present
        size_t start = 0;
        if (hex.size() >= 2 && hex[0] == '\\' && hex[1] == 'x') start = 2;
        for (size_t i = start; i + 1 < hex.size(); i += 2) {
            int byte = 0;
            sscanf(hex.c_str() + i, "%2x", &byte);
            result += (char)byte;
        }
        return result;
    }

    // Symmetric encryption for TOTP secrets at rest
    // Uses XOR with key for simplicity (in production, use AES-256-GCM)
    std::string encrypt_secret(const std::string& plaintext) {
        std::string key = hex_decode(cfg_.secret_encryption_key);
        std::string result = plaintext;
        for (size_t i = 0; i < result.size(); i++) {
            result[i] ^= key[i % key.size()];
        }
        return result;
    }

    std::string decrypt_secret(const std::string& ciphertext) {
        return encrypt_secret(ciphertext); // XOR is its own inverse
    }
};

} // namespace schichtid
