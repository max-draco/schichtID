#pragma once
#include <ctime>
#include <string>
#include <vector>
#include <sstream>

#include <pqxx/pqxx>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/bn.h>
#include <openssl/core_names.h>

#include "../../../includes/libs/json.hpp"
#include <jwt-cpp/jwt.h>

#include "../config.h"
#include "../../../includes/wsDbConfig/wsDbConfig.h"
#include "../../Auth/util/crypto.h"

namespace schichtid {

struct KeysApiOut {
    int code{0};
    std::string message;
    nlohmann::json resource = nlohmann::json::object();
};

class KeysService {
public:
    KeysService(wsDbConfig& db, const KeysConfig& cfg) : db_(db), cfg_(cfg) {}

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
    // GET /.well-known/jwks.json (PUBLIC)
    // =========================
    KeysApiOut get_jwks() {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec(
                "SELECT kid, alg, public_jwk FROM signing_keys "
                "WHERE status IN ('active','retiring') "
                "AND (expires_at IS NULL OR expires_at > now()) "
                "ORDER BY not_before DESC"
            );
            w.commit();

            nlohmann::json keys_arr = nlohmann::json::array();
            for (const auto& row : r) {
                nlohmann::json jwk = nlohmann::json::parse(row[2].c_str());
                jwk["kid"] = std::string(row[0].c_str());
                jwk["alg"] = std::string(row[1].c_str());
                jwk["use"] = "sig";
                keys_arr.push_back(jwk);
            }

            return {1, "ok", {{"keys", keys_arr}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // GET /v1/keys (admin - list all keys with metadata)
    // =========================
    KeysApiOut list_keys() {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec(
                "SELECT kid, alg, status, not_before, expires_at "
                "FROM signing_keys ORDER BY not_before DESC"
            );
            w.commit();

            nlohmann::json keys = nlohmann::json::array();
            for (const auto& row : r) {
                keys.push_back({
                    {"kid", std::string(row[0].c_str())},
                    {"alg", std::string(row[1].c_str())},
                    {"status", std::string(row[2].c_str())},
                    {"not_before", std::string(row[3].c_str())},
                    {"expires_at", row[4].is_null() ? "" : std::string(row[4].c_str())}
                });
            }

            return {1, "ok", {{"keys", keys}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/keys/rotate
    // =========================
    KeysApiOut rotate_key() {
        try {
            pqxx::work w(db_.conn());

            // Generate a new ES256 key pair
            std::string kid = "kid_" + random_token(16);
            std::string alg = cfg_.default_algorithm;

            // Generate EC P-256 key
            EVP_PKEY* pkey = nullptr;
            EVP_PKEY_CTX* pctx = EVP_PKEY_CTX_new_id(EVP_PKEY_EC, nullptr);
            EVP_PKEY_keygen_init(pctx);
            EVP_PKEY_CTX_set_ec_paramgen_curve_nid(pctx, NID_X9_62_prime256v1);
            EVP_PKEY_keygen(pctx, &pkey);
            EVP_PKEY_CTX_free(pctx);

            if (!pkey) return {0, "key generation failed"};

            // Extract public key as JWK
            nlohmann::json public_jwk;
            public_jwk["kty"] = "EC";
            public_jwk["crv"] = "P-256";

            // Get x and y coordinates
            BIGNUM* x_bn = nullptr;
            BIGNUM* y_bn = nullptr;
            EVP_PKEY_get_bn_param(pkey, OSSL_PKEY_PARAM_EC_PUB_X, &x_bn);
            EVP_PKEY_get_bn_param(pkey, OSSL_PKEY_PARAM_EC_PUB_Y, &y_bn);

            if (x_bn && y_bn) {
                unsigned char x_buf[32], y_buf[32];
                BN_bn2binpad(x_bn, x_buf, 32);
                BN_bn2binpad(y_bn, y_buf, 32);
                public_jwk["x"] = base64url_encode(x_buf, 32);
                public_jwk["y"] = base64url_encode(y_buf, 32);
            }

            BN_free(x_bn);
            BN_free(y_bn);

            // Serialize private key to PEM
            BIO* bio = BIO_new(BIO_s_mem());
            PEM_write_bio_PrivateKey(bio, pkey, nullptr, nullptr, 0, nullptr, nullptr);
            char* pem_data = nullptr;
            long pem_len = BIO_get_mem_data(bio, &pem_data);
            std::string private_pem(pem_data, pem_len);
            BIO_free(bio);
            EVP_PKEY_free(pkey);

            // Encrypt private key for storage
            std::string encrypted = xor_encrypt(private_pem);
            std::string encrypted_hex = hex_encode(encrypted);

            // Retire old active keys
            w.exec("UPDATE signing_keys SET status='retiring' WHERE status='active'");

            // Calculate expiry
            long long expire_epoch = (long long)std::time(nullptr) +
                                     cfg_.default_key_lifetime_days * 86400LL;

            // Insert new key
            w.exec_params(
                "INSERT INTO signing_keys (kid, alg, public_jwk, private_enc, not_before, expires_at, status) "
                "VALUES ($1, $2, $3::jsonb, $4::bytea, now(), to_timestamp($5), 'active')",
                kid, alg, public_jwk.dump(), "\\x" + encrypted_hex, expire_epoch
            );

            w.commit();

            return {1, "key rotated", {
                {"kid", kid},
                {"alg", alg},
                {"status", "active"},
                {"expires_in_days", cfg_.default_key_lifetime_days}
            }};
        } catch (const std::exception& e) {
            return {0, std::string("rotate failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/keys/:kid/retire
    // =========================
    KeysApiOut retire_key(const std::string& kid) {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "UPDATE signing_keys SET status='retired' WHERE kid=$1 AND status != 'retired'",
                kid
            );
            w.commit();

            if (r.affected_rows() == 0) return {0, "key not found or already retired"};
            return {1, "key retired", {{"kid", kid}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // DELETE /v1/keys/:kid
    // =========================
    KeysApiOut delete_key(const std::string& kid) {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "DELETE FROM signing_keys WHERE kid=$1 AND status='retired'",
                kid
            );
            w.commit();

            if (r.affected_rows() == 0) return {0, "key not found or not retired (retire first)"};
            return {1, "key deleted"};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // GET /v1/keys/active
    // =========================
    KeysApiOut get_active_key() {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec(
                "SELECT kid, alg, not_before, expires_at FROM signing_keys "
                "WHERE status='active' ORDER BY not_before DESC LIMIT 1"
            );
            w.commit();

            if (r.empty()) return {0, "no active key"};

            return {1, "ok", {
                {"kid", std::string(r[0][0].c_str())},
                {"alg", std::string(r[0][1].c_str())},
                {"not_before", std::string(r[0][2].c_str())},
                {"expires_at", r[0][3].is_null() ? "" : std::string(r[0][3].c_str())}
            }};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

private:
    wsDbConfig& db_;
    const KeysConfig& cfg_;

    static std::string base64url_encode(const unsigned char* data, size_t len) {
        static const char* b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string result;
        int val = 0, valb = -6;
        for (size_t i = 0; i < len; i++) {
            val = (val << 8) + data[i];
            valb += 8;
            while (valb >= 0) {
                result += b64[(val >> valb) & 0x3f];
                valb -= 6;
            }
        }
        if (valb > -6) result += b64[((val << 8) >> (valb + 8)) & 0x3f];

        // Convert to URL-safe: + -> -, / -> _, remove =
        for (char& c : result) {
            if (c == '+') c = '-';
            else if (c == '/') c = '_';
        }
        return result;
    }

    static std::string hex_encode(const std::string& data) {
        std::string result;
        for (unsigned char c : data) {
            char buf[3];
            snprintf(buf, sizeof(buf), "%02x", c);
            result += buf;
        }
        return result;
    }

    std::string xor_encrypt(const std::string& data) {
        std::string key;
        for (size_t i = 0; i + 1 < cfg_.master_key.size(); i += 2) {
            int byte = 0;
            sscanf(cfg_.master_key.c_str() + i, "%2x", &byte);
            key += (char)byte;
        }

        std::string result = data;
        for (size_t i = 0; i < result.size(); i++) {
            result[i] ^= key[i % key.size()];
        }
        return result;
    }
};

} // namespace schichtid
