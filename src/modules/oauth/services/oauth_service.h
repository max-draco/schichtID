#pragma once
#include <ctime>
#include <string>
#include <vector>
#include <sstream>
#include <algorithm>

#include <pqxx/pqxx>
#include <openssl/sha.h>

#include "../../../includes/libs/json.hpp"
#include <jwt-cpp/jwt.h>

#include "../config.h"
#include "../../../includes/wsDbConfig/wsDbConfig.h"
#include "../../Auth/util/crypto.h"
//optional include
#include <optional>
namespace schichtid {

struct OAuthApiOut {
    int code{0};
    std::string message;
    nlohmann::json resource = nlohmann::json::object();
};

class OAuthService {
public:
    OAuthService(wsDbConfig& db, const OAuthConfig& cfg) : db_(db), cfg_(cfg) {}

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
    // Client management
    // =========================
    OAuthApiOut create_client(const nlohmann::json& in) {
        try {
            std::string name = in.value("name", "");
            std::string client_type = in.value("client_type", "public");
            auto grants = in.value("allowed_grants", nlohmann::json::array());
            auto redirect_uris = in.value("redirect_uris", nlohmann::json::array());

            if (name.empty()) return {0, "name required"};
            if (client_type != "public" && client_type != "confidential")
                return {0, "client_type must be public or confidential"};

            std::string client_id = "cid_" + random_token(24);
            std::string client_secret = "";
            std::string secret_hash = "";

            if (client_type == "confidential") {
                client_secret = "cs_" + random_token(40);
                secret_hash = sha256_hex(client_secret);
            }

            std::string grants_pg = "{";
            for (size_t i = 0; i < grants.size(); i++) {
                if (i > 0) grants_pg += ",";
                grants_pg += grants[i].get<std::string>();
            }
            grants_pg += "}";

            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "INSERT INTO oauth_clients (client_id, client_secret_hash, client_type, name, allowed_grants) "
                "VALUES ($1, $2, $3, $4, $5::text[]) RETURNING id",
      client_id,
secret_hash.empty()
    ? std::optional<std::string>{}
    : std::optional<std::string>{secret_hash},
client_type, name, grants_pg
            );

            std::string internal_id = r[0][0].c_str();

            // Add redirect URIs
            for (const auto& uri : redirect_uris) {
                w.exec_params(
                    "INSERT INTO oauth_redirect_uris (client_id, uri) VALUES ($1, $2)",
                    internal_id, uri.get<std::string>()
                );
            }

            w.commit();

            nlohmann::json result = {
                {"id", internal_id},
                {"client_id", client_id},
                {"client_type", client_type},
                {"name", name}
            };
            if (!client_secret.empty()) {
                result["client_secret"] = client_secret;
            }

            return {1, "client created", result};
        } catch (const std::exception& e) {
            return {0, std::string("create failed: ") + e.what()};
        }
    }

    OAuthApiOut list_clients() {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec(
                "SELECT id, client_id, client_type, name, allowed_grants, "
                "disabled_at IS NOT NULL as disabled, created_at "
                "FROM oauth_clients ORDER BY created_at DESC"
            );
            w.commit();

            nlohmann::json clients = nlohmann::json::array();
            for (const auto& row : r) {
                clients.push_back({
                    {"id", std::string(row[0].c_str())},
                    {"client_id", std::string(row[1].c_str())},
                    {"client_type", std::string(row[2].c_str())},
                    {"name", std::string(row[3].c_str())},
                    {"allowed_grants", std::string(row[4].c_str())},
                    {"disabled", row[5].as<bool>()},
                    {"created_at", std::string(row[6].c_str())}
                });
            }

            return {1, "ok", {{"clients", clients}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    OAuthApiOut get_client(const std::string& client_id) {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "SELECT c.id, c.client_id, c.client_type, c.name, c.allowed_grants, "
                "c.disabled_at, c.created_at "
                "FROM oauth_clients c WHERE c.client_id=$1",
                client_id
            );

            if (r.empty()) { w.commit(); return {0, "client not found"}; }

            std::string internal_id = r[0][0].c_str();

            auto uris = w.exec_params(
                "SELECT uri FROM oauth_redirect_uris WHERE client_id=$1",
                internal_id
            );

            auto scopes = w.exec_params(
                "SELECT scope FROM oauth_client_scopes WHERE client_id=$1",
                internal_id
            );

            w.commit();

            nlohmann::json uri_arr = nlohmann::json::array();
            for (const auto& u : uris) uri_arr.push_back(std::string(u[0].c_str()));

            nlohmann::json scope_arr = nlohmann::json::array();
            for (const auto& s : scopes) scope_arr.push_back(std::string(s[0].c_str()));

            return {1, "ok", {
                {"id", std::string(r[0][0].c_str())},
                {"client_id", std::string(r[0][1].c_str())},
                {"client_type", std::string(r[0][2].c_str())},
                {"name", std::string(r[0][3].c_str())},
                {"allowed_grants", std::string(r[0][4].c_str())},
                {"disabled_at", r[0][5].is_null() ? "" : std::string(r[0][5].c_str())},
                {"redirect_uris", uri_arr},
                {"scopes", scope_arr},
                {"created_at", std::string(r[0][6].c_str())}
            }};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    OAuthApiOut disable_client(const std::string& client_id) {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "UPDATE oauth_clients SET disabled_at=now(), updated_at=now() "
                "WHERE client_id=$1 AND disabled_at IS NULL",
                client_id
            );
            w.commit();

            if (r.affected_rows() == 0) return {0, "client not found or already disabled"};
            return {1, "client disabled"};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    OAuthApiOut enable_client(const std::string& client_id) {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "UPDATE oauth_clients SET disabled_at=NULL, updated_at=now() "
                "WHERE client_id=$1 AND disabled_at IS NOT NULL",
                client_id
            );
            w.commit();

            if (r.affected_rows() == 0) return {0, "client not found or already enabled"};
            return {1, "client enabled"};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    OAuthApiOut delete_client(const std::string& client_id) {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params("DELETE FROM oauth_clients WHERE client_id=$1", client_id);
            w.commit();

            if (r.affected_rows() == 0) return {0, "client not found"};
            return {1, "client deleted"};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // Scopes management
    // =========================
    OAuthApiOut list_scopes() {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec("SELECT scope, description FROM oauth_scopes ORDER BY scope");
            w.commit();

            nlohmann::json scopes = nlohmann::json::array();
            for (const auto& row : r) {
                scopes.push_back({
                    {"scope", std::string(row[0].c_str())},
                    {"description", row[1].is_null() ? "" : std::string(row[1].c_str())}
                });
            }

            return {1, "ok", {{"scopes", scopes}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    OAuthApiOut create_scope(const std::string& scope, const std::string& description) {
        if (scope.empty()) return {0, "scope required"};
        try {
            pqxx::work w(db_.conn());
            w.exec_params(
                "INSERT INTO oauth_scopes (scope, description) VALUES ($1, $2) ON CONFLICT DO NOTHING",
                scope, description
            );
            w.commit();
            return {1, "scope created", {{"scope", scope}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    OAuthApiOut delete_scope(const std::string& scope) {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params("DELETE FROM oauth_scopes WHERE scope=$1", scope);
            w.commit();
            if (r.affected_rows() == 0) return {0, "scope not found"};
            return {1, "scope deleted"};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // Authorization code flow (PKCE)
    // =========================
    OAuthApiOut authorize(const std::string& user_id, const nlohmann::json& in) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            std::string client_id_str = in.value("client_id", "");
            std::string redirect_uri = in.value("redirect_uri", "");
            std::string code_challenge = in.value("code_challenge", "");
            std::string code_challenge_method = in.value("code_challenge_method", "S256");
            std::string nonce = in.value("nonce", "");
            auto scopes_arr = in.value("scopes", nlohmann::json::array());

            if (client_id_str.empty()) return {0, "client_id required"};
            if (redirect_uri.empty()) return {0, "redirect_uri required"};
            if (code_challenge.empty()) return {0, "code_challenge required (PKCE)"};

            pqxx::work w(db_.conn());

            // Verify client
            auto cl = w.exec_params(
                "SELECT id FROM oauth_clients WHERE client_id=$1 AND disabled_at IS NULL",
                client_id_str
            );
            if (cl.empty()) return {0, "invalid or disabled client"};
            std::string internal_client_id = cl[0][0].c_str();

            // Verify redirect URI
            auto uri_check = w.exec_params(
                "SELECT 1 FROM oauth_redirect_uris WHERE client_id=$1 AND uri=$2",
                internal_client_id, redirect_uri
            );
            if (uri_check.empty()) return {0, "redirect_uri not registered"};

            // Generate authorization code
            std::string code = random_token(48);
            std::string code_hash = sha256_hex(code);

            std::string scopes_pg = "{";
            for (size_t i = 0; i < scopes_arr.size(); i++) {
                if (i > 0) scopes_pg += ",";
                scopes_pg += scopes_arr[i].get<std::string>();
            }
            scopes_pg += "}";

            long long exp = (long long)std::time(nullptr) + cfg_.auth_code_ttl_seconds;

            w.exec_params(
                "INSERT INTO oauth_auth_codes (code_hash, client_id, user_id, redirect_uri, "
                "scopes, code_challenge, code_challenge_method, nonce, expires_at) "
                "VALUES ($1, $2, $3, $4, $5::text[], $6, $7, $8, to_timestamp($9))",
                code_hash, internal_client_id, user_id, redirect_uri,
                scopes_pg, code_challenge, code_challenge_method,
                nonce.empty()
    ? std::optional<std::string>{}
    : std::optional<std::string>{nonce}, exp
            );

            // Store consent
            w.exec_params(
                "INSERT INTO oauth_consents (user_id, client_id, scopes) "
                "VALUES ($1, $2, $3::text[]) "
                "ON CONFLICT (user_id, client_id) DO UPDATE SET scopes=$3::text[], updated_at=now()",
                user_id, internal_client_id, scopes_pg
            );

            w.commit();

            return {1, "authorization code issued", {
                {"code", code},
                {"redirect_uri", redirect_uri},
                {"expires_in", cfg_.auth_code_ttl_seconds}
            }};
        } catch (const std::exception& e) {
            return {0, std::string("authorize failed: ") + e.what()};
        }
    }

    // =========================
    // POST /oauth/token (code exchange)
    // =========================
    OAuthApiOut token_exchange(const nlohmann::json& in) {
        try {
            std::string grant_type = in.value("grant_type", "");

            if (grant_type == "authorization_code") {
                return exchange_auth_code(in);
            } else if (grant_type == "refresh_token") {
                return refresh_token(in);
            } else if (grant_type == "urn:ietf:params:oauth:grant-type:device_code") {
                return exchange_device_code(in);
            }

            return {0, "unsupported grant_type"};
        } catch (const std::exception& e) {
            return {0, std::string("token exchange failed: ") + e.what()};
        }
    }

    // =========================
    // Device authorization flow
    // =========================
    OAuthApiOut device_authorize(const nlohmann::json& in) {
        try {
            std::string client_id_str = in.value("client_id", "");
            auto scopes_arr = in.value("scopes", nlohmann::json::array());

            if (client_id_str.empty()) return {0, "client_id required"};

            pqxx::work w(db_.conn());
            auto cl = w.exec_params(
                "SELECT id FROM oauth_clients WHERE client_id=$1 AND disabled_at IS NULL",
                client_id_str
            );
            if (cl.empty()) return {0, "invalid client"};
            std::string internal_id = cl[0][0].c_str();

            std::string device_code = random_token(48);
            std::string device_code_hash = sha256_hex(device_code);
            std::string user_code = random_numeric_code(4) + "-" + random_numeric_code(4);

            std::string scopes_pg = "{";
            for (size_t i = 0; i < scopes_arr.size(); i++) {
                if (i > 0) scopes_pg += ",";
                scopes_pg += scopes_arr[i].get<std::string>();
            }
            scopes_pg += "}";

            long long exp = (long long)std::time(nullptr) + cfg_.device_code_ttl_seconds;

            w.exec_params(
                "INSERT INTO oauth_device_codes (device_code_hash, user_code, client_id, scopes, expires_at) "
                "VALUES ($1, $2, $3, $4::text[], to_timestamp($5))",
                device_code_hash, user_code, internal_id, scopes_pg, exp
            );
            w.commit();

            return {1, "device authorization initiated", {
                {"device_code", device_code},
                {"user_code", user_code},
                {"verification_uri", cfg_.base_url + "/device"},
                {"expires_in", cfg_.device_code_ttl_seconds},
                {"interval", cfg_.device_code_interval}
            }};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/oauth/device/approve (user approves device code)
    // =========================
    OAuthApiOut device_approve(const std::string& user_id, const std::string& user_code) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "UPDATE oauth_device_codes SET user_id=$1, status='approved' "
                "WHERE user_code=$2 AND status='pending' AND expires_at > now()",
                user_id, user_code
            );
            w.commit();

            if (r.affected_rows() == 0) return {0, "invalid or expired user code"};
            return {1, "device approved"};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // Consent management
    // =========================
    OAuthApiOut list_consents(const std::string& user_id) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "SELECT c.client_id, oc.name, c.scopes, c.created_at, c.updated_at "
                "FROM oauth_consents c "
                "JOIN oauth_clients oc ON oc.id=c.client_id "
                "WHERE c.user_id=$1 ORDER BY c.updated_at DESC",
                user_id
            );
            w.commit();

            nlohmann::json consents = nlohmann::json::array();
            for (const auto& row : r) {
                consents.push_back({
                    {"client_id", std::string(row[0].c_str())},
                    {"client_name", std::string(row[1].c_str())},
                    {"scopes", std::string(row[2].c_str())},
                    {"created_at", std::string(row[3].c_str())},
                    {"updated_at", std::string(row[4].c_str())}
                });
            }

            return {1, "ok", {{"consents", consents}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    OAuthApiOut revoke_consent(const std::string& user_id, const std::string& client_id_str) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());

            auto cl = w.exec_params(
                "SELECT id FROM oauth_clients WHERE client_id=$1", client_id_str
            );
            if (cl.empty()) return {0, "client not found"};
            std::string internal_id = cl[0][0].c_str();

            w.exec_params("DELETE FROM oauth_consents WHERE user_id=$1 AND client_id=$2",
                          user_id, internal_id);
            // Also revoke all refresh tokens
            w.exec_params(
                "UPDATE oauth_refresh_tokens SET revoked_at=now() "
                "WHERE user_id=$1 AND client_id=$2 AND revoked_at IS NULL",
                user_id, internal_id
            );
            w.commit();

            return {1, "consent revoked"};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // Token revocation (RFC 7009)
    // =========================
    OAuthApiOut revoke_token(const std::string& token_value) {
        if (token_value.empty()) return {0, "token required"};

        try {
            std::string token_hash = sha256_hex(token_value);
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "UPDATE oauth_refresh_tokens SET revoked_at=now() "
                "WHERE token_hash=$1 AND revoked_at IS NULL",
                token_hash
            );
            w.commit();

            return {1, "token revoked"};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // OpenID discovery
    // =========================
    OAuthApiOut openid_configuration() {
        nlohmann::json config = {
            {"issuer", cfg_.jwt_issuer},
            {"authorization_endpoint", cfg_.base_url + "/oauth/authorize"},
            {"token_endpoint", cfg_.base_url + "/oauth/token"},
            {"userinfo_endpoint", cfg_.base_url + "/v1/identity/me"},
            {"jwks_uri", cfg_.base_url + "/.well-known/jwks.json"},
            {"revocation_endpoint", cfg_.base_url + "/oauth/revoke"},
            {"device_authorization_endpoint", cfg_.base_url + "/oauth/device/authorize"},
            {"response_types_supported", nlohmann::json::array({"code"})},
            {"grant_types_supported", nlohmann::json::array({
                "authorization_code", "refresh_token",
                "urn:ietf:params:oauth:grant-type:device_code"
            })},
            {"code_challenge_methods_supported", nlohmann::json::array({"S256"})},
            {"token_endpoint_auth_methods_supported", nlohmann::json::array({
                "client_secret_post", "none"
            })},
            {"subject_types_supported", nlohmann::json::array({"public"})},
            {"id_token_signing_alg_values_supported", nlohmann::json::array({"ES256", "HS256"})},
            {"scopes_supported", nlohmann::json::array({"openid", "profile", "email"})}
        };

        return {1, "ok", config};
    }

private:
    wsDbConfig& db_;
    const OAuthConfig& cfg_;

    OAuthApiOut exchange_auth_code(const nlohmann::json& in) {
        std::string code = in.value("code", "");
        std::string redirect_uri = in.value("redirect_uri", "");
        std::string code_verifier = in.value("code_verifier", "");
        std::string client_id_str = in.value("client_id", "");

        if (code.empty() || redirect_uri.empty() || code_verifier.empty())
            return {0, "code, redirect_uri, code_verifier required"};

        std::string code_hash = sha256_hex(code);

        pqxx::work w(db_.conn());
        auto r = w.exec_params(
            "SELECT client_id, user_id, redirect_uri, scopes, code_challenge, "
            "code_challenge_method, nonce, consumed_at "
            "FROM oauth_auth_codes WHERE code_hash=$1 AND expires_at > now()",
            code_hash
        );

        if (r.empty()) return {0, "invalid or expired code"};
        if (!r[0][7].is_null()) return {0, "code already consumed"};

        std::string stored_redirect = r[0][2].c_str();
        if (stored_redirect != redirect_uri) return {0, "redirect_uri mismatch"};

        // Verify PKCE
        std::string challenge = r[0][4].c_str();
        std::string method = r[0][5].c_str();

        if (method == "S256") {
            std::string computed = sha256_base64url(code_verifier);
            if (computed != challenge) return {0, "PKCE verification failed"};
        }

        std::string user_id = r[0][1].c_str();
        std::string internal_client_id = r[0][0].c_str();
        std::string nonce_val = r[0][6].is_null() ? "" : std::string(r[0][6].c_str());

        // Mark code as consumed
        w.exec_params("UPDATE oauth_auth_codes SET consumed_at=now() WHERE code_hash=$1", code_hash);

        // Issue access token
        auto access_token = jwt::create()
            .set_issuer(cfg_.jwt_issuer)
            .set_subject(user_id)
            .set_payload_claim("uid", jwt::claim(user_id))
            .set_issued_at(std::chrono::system_clock::now())
            .set_expires_at(std::chrono::system_clock::now() +
                           std::chrono::seconds(cfg_.access_token_ttl_seconds))
            .sign(jwt::algorithm::hs256{cfg_.jwt_secret});

        // Issue refresh token
        std::string refresh_raw = random_token(48);
        std::string refresh_hash = sha256_hex(refresh_raw);
        long long refresh_exp = (long long)std::time(nullptr) +
                                cfg_.refresh_token_ttl_days * 86400LL;

        std::string scopes_str = r[0][3].c_str();

        w.exec_params(
            "INSERT INTO oauth_refresh_tokens (token_hash, user_id, client_id, scopes, expires_at) "
            "VALUES ($1, $2, $3, $4::text[], to_timestamp($5))",
            refresh_hash, user_id, internal_client_id, scopes_str, refresh_exp
        );

        w.commit();

        return {1, "token issued", {
            {"access_token", access_token},
            {"token_type", "Bearer"},
            {"expires_in", cfg_.access_token_ttl_seconds},
            {"refresh_token", refresh_raw}
        }};
    }

    OAuthApiOut refresh_token(const nlohmann::json& in) {
        std::string refresh_raw = in.value("refresh_token", "");
        if (refresh_raw.empty()) return {0, "refresh_token required"};

        std::string token_hash = sha256_hex(refresh_raw);

        pqxx::work w(db_.conn());
        auto r = w.exec_params(
            "SELECT id, user_id, client_id, scopes FROM oauth_refresh_tokens "
            "WHERE token_hash=$1 AND revoked_at IS NULL AND expires_at > now()",
            token_hash
        );

        if (r.empty()) return {0, "invalid or expired refresh token"};

        std::string old_id = r[0][0].c_str();
        std::string user_id = r[0][1].c_str();
        std::string client_id = r[0][2].c_str();
        std::string scopes_str = r[0][3].c_str();

        // Rotate: revoke old, issue new
        w.exec_params("UPDATE oauth_refresh_tokens SET revoked_at=now(), last_used_at=now() WHERE id=$1", old_id);

        std::string new_refresh_raw = random_token(48);
        std::string new_refresh_hash = sha256_hex(new_refresh_raw);
        long long refresh_exp = (long long)std::time(nullptr) +
                                cfg_.refresh_token_ttl_days * 86400LL;

        w.exec_params(
            "INSERT INTO oauth_refresh_tokens (token_hash, user_id, client_id, scopes, rotated_from, expires_at) "
            "VALUES ($1, $2, $3, $4::text[], $5, to_timestamp($6))",
            new_refresh_hash, user_id, client_id, scopes_str, old_id, refresh_exp
        );

        auto access_token = jwt::create()
            .set_issuer(cfg_.jwt_issuer)
            .set_subject(user_id)
            .set_payload_claim("uid", jwt::claim(user_id))
            .set_issued_at(std::chrono::system_clock::now())
            .set_expires_at(std::chrono::system_clock::now() +
                           std::chrono::seconds(cfg_.access_token_ttl_seconds))
            .sign(jwt::algorithm::hs256{cfg_.jwt_secret});

        w.commit();

        return {1, "token refreshed", {
            {"access_token", access_token},
            {"token_type", "Bearer"},
            {"expires_in", cfg_.access_token_ttl_seconds},
            {"refresh_token", new_refresh_raw}
        }};
    }

    OAuthApiOut exchange_device_code(const nlohmann::json& in) {
        std::string device_code = in.value("device_code", "");
        if (device_code.empty()) return {0, "device_code required"};

        std::string device_code_hash = sha256_hex(device_code);

        pqxx::work w(db_.conn());
        auto r = w.exec_params(
            "SELECT user_id, client_id, scopes, status FROM oauth_device_codes "
            "WHERE device_code_hash=$1 AND expires_at > now()",
            device_code_hash
        );

        if (r.empty()) return {0, "invalid or expired device code"};

        std::string status = r[0][3].c_str();
        if (status == "pending") return {0, "authorization_pending"};
        if (status == "denied") return {0, "access_denied"};

        if (r[0][0].is_null()) return {0, "authorization_pending"};

        std::string user_id = r[0][0].c_str();
        std::string client_id = r[0][1].c_str();
        std::string scopes_str = r[0][2].c_str();

        // Delete consumed device code
        w.exec_params("DELETE FROM oauth_device_codes WHERE device_code_hash=$1", device_code_hash);

        auto access_token = jwt::create()
            .set_issuer(cfg_.jwt_issuer)
            .set_subject(user_id)
            .set_payload_claim("uid", jwt::claim(user_id))
            .set_issued_at(std::chrono::system_clock::now())
            .set_expires_at(std::chrono::system_clock::now() +
                           std::chrono::seconds(cfg_.access_token_ttl_seconds))
            .sign(jwt::algorithm::hs256{cfg_.jwt_secret});

        std::string refresh_raw = random_token(48);
        std::string refresh_hash = sha256_hex(refresh_raw);
        long long refresh_exp = (long long)std::time(nullptr) +
                                cfg_.refresh_token_ttl_days * 86400LL;

        w.exec_params(
            "INSERT INTO oauth_refresh_tokens (token_hash, user_id, client_id, scopes, expires_at) "
            "VALUES ($1, $2, $3, $4::text[], to_timestamp($5))",
            refresh_hash, user_id, client_id, scopes_str, refresh_exp
        );

        w.commit();

        return {1, "token issued", {
            {"access_token", access_token},
            {"token_type", "Bearer"},
            {"expires_in", cfg_.access_token_ttl_seconds},
            {"refresh_token", refresh_raw}
        }};
    }

    static std::string sha256_base64url(const std::string& input) {
        unsigned char hash[SHA256_DIGEST_LENGTH];
        SHA256(reinterpret_cast<const unsigned char*>(input.data()), input.size(), hash);

        static const char* b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string result;
        int val = 0, valb = -6;
        for (int i = 0; i < SHA256_DIGEST_LENGTH; i++) {
            val = (val << 8) + hash[i];
            valb += 8;
            while (valb >= 0) {
                result += b64[(val >> valb) & 0x3f];
                valb -= 6;
            }
        }
        if (valb > -6) result += b64[((val << 8) >> (valb + 8)) & 0x3f];

        for (char& c : result) {
            if (c == '+') c = '-';
            else if (c == '/') c = '_';
        }
        // Remove trailing '='
        while (!result.empty() && result.back() == '=') result.pop_back();

        return result;
    }
};

} // namespace schichtid
