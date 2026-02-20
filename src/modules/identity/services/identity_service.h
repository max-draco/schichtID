#pragma once
#include <ctime>
#include <string>
#include <algorithm>

#include <pqxx/pqxx>
#include "../../../includes/libs/json.hpp"
#include <jwt-cpp/jwt.h>

#include "../config.h"
#include "../../../includes/wsDbConfig/wsDbConfig.h"
#include "../../Auth/util/crypto.h"
#include "../../Auth/util/http_client.h"

namespace schichtid {

struct ApiOut {
    int code{0};
    std::string message;
    nlohmann::json resource = nlohmann::json::object();
};

class IdentityService {
public:
    IdentityService(wsDbConfig& db, const IdentityConfig& cfg) : db_(db), cfg_(cfg) {}

    // Verify JWT and return user_id, empty string on failure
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
    // GET /v1/identity/me
    // =========================
    ApiOut get_me(const std::string& user_id) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "SELECT id, email, whatsappnumber, display_name, avatar_url, "
                "locale, timezone, email_verified, status, metadata, "
                "created_at, last_activity, updated_at "
                "FROM users WHERE id=$1",
                user_id
            );
            w.commit();

            if (r.empty()) return {0, "user not found"};

            nlohmann::json user;
            user["id"] = std::string(r[0][0].c_str());
            user["email"] = r[0][1].is_null() ? "" : std::string(r[0][1].c_str());
            user["whatsappnumber"] = r[0][2].is_null() ? "" : std::string(r[0][2].c_str());
            user["display_name"] = r[0][3].is_null() ? "" : std::string(r[0][3].c_str());
            user["avatar_url"] = r[0][4].is_null() ? "" : std::string(r[0][4].c_str());
            user["locale"] = r[0][5].is_null() ? "en" : std::string(r[0][5].c_str());
            user["timezone"] = r[0][6].is_null() ? "UTC" : std::string(r[0][6].c_str());
            user["email_verified"] = r[0][7].as<bool>();
            user["status"] = std::string(r[0][8].c_str());
            user["metadata"] = r[0][9].is_null() ? nlohmann::json::object() : nlohmann::json::parse(r[0][9].c_str());
            user["created_at"] = std::string(r[0][10].c_str());
            user["last_activity"] = r[0][11].is_null() ? "" : std::string(r[0][11].c_str());
            user["updated_at"] = std::string(r[0][12].c_str());

            return {1, "ok", {{"user", user}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // PUT /v1/identity/me
    // =========================
    ApiOut update_me(const std::string& user_id, const nlohmann::json& in) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());

            std::vector<std::string> sets;
            std::vector<std::string> vals;

            if (in.contains("display_name") && in["display_name"].is_string()) {
                sets.push_back("display_name=$" + std::to_string(sets.size()+2));
                vals.push_back(in["display_name"].get<std::string>());
            }
            if (in.contains("avatar_url") && in["avatar_url"].is_string()) {
                sets.push_back("avatar_url=$" + std::to_string(sets.size()+2));
                vals.push_back(in["avatar_url"].get<std::string>());
            }
            if (in.contains("locale") && in["locale"].is_string()) {
                sets.push_back("locale=$" + std::to_string(sets.size()+2));
                vals.push_back(in["locale"].get<std::string>());
            }
            if (in.contains("timezone") && in["timezone"].is_string()) {
                sets.push_back("timezone=$" + std::to_string(sets.size()+2));
                vals.push_back(in["timezone"].get<std::string>());
            }
            if (in.contains("metadata") && in["metadata"].is_object()) {
                sets.push_back("metadata=$" + std::to_string(sets.size()+2));
                vals.push_back(in["metadata"].dump());
            }

            if (sets.empty()) return {0, "no fields to update"};

            sets.push_back("updated_at=now()");

            std::string sql = "UPDATE users SET ";
            for (size_t i = 0; i < sets.size(); i++) {
                if (i > 0) sql += ", ";
                sql += sets[i];
            }
            sql += " WHERE id=$1";

            // Build params dynamically using exec0 with string concat
            // For simplicity, use parameterized query with exec_params
            pqxx::params params;
            params.append(user_id);
            for (auto& v : vals) params.append(v);

            w.exec_params(sql, params);
            w.commit();

            return get_me(user_id);
        } catch (const std::exception& e) {
            return {0, std::string("update failed: ") + e.what()};
        }
    }

    // =========================
    // GET /v1/identity/users (admin)
    // =========================
    ApiOut list_users(int page, int page_size, const std::string& status_filter,
                      const std::string& search) {
        try {
            if (page < 1) page = 1;
            if (page_size < 1) page_size = cfg_.default_page_size;
            if (page_size > cfg_.max_page_size) page_size = cfg_.max_page_size;

            int offset = (page - 1) * page_size;

            pqxx::work w(db_.conn());

            std::string where = "WHERE 1=1";
            if (!status_filter.empty()) {
                where += " AND status=" + w.quote(status_filter);
            }
            if (!search.empty()) {
                std::string q = "%" + search + "%";
                where += " AND (email ILIKE " + w.quote(q) +
                         " OR display_name ILIKE " + w.quote(q) +
                         " OR whatsappnumber ILIKE " + w.quote(q) + ")";
            }

            auto count_r = w.exec("SELECT count(*) FROM users " + where);
            int total = count_r[0][0].as<int>();

            auto r = w.exec(
                "SELECT id, email, whatsappnumber, display_name, status, created_at "
                "FROM users " + where +
                " ORDER BY created_at DESC LIMIT " + std::to_string(page_size) +
                " OFFSET " + std::to_string(offset)
            );
            w.commit();

            nlohmann::json users = nlohmann::json::array();
            for (const auto& row : r) {
                nlohmann::json u;
                u["id"] = std::string(row[0].c_str());
                u["email"] = row[1].is_null() ? "" : std::string(row[1].c_str());
                u["whatsappnumber"] = row[2].is_null() ? "" : std::string(row[2].c_str());
                u["display_name"] = row[3].is_null() ? "" : std::string(row[3].c_str());
                u["status"] = std::string(row[4].c_str());
                u["created_at"] = std::string(row[5].c_str());
                users.push_back(u);
            }

            return {1, "ok", {
                {"users", users},
                {"pagination", {
                    {"page", page},
                    {"page_size", page_size},
                    {"total", total},
                    {"total_pages", (total + page_size - 1) / page_size}
                }}
            }};
        } catch (const std::exception& e) {
            return {0, std::string("list failed: ") + e.what()};
        }
    }

    // =========================
    // GET /v1/identity/users/:id
    // =========================
    ApiOut get_user(const std::string& target_id) {
        return get_me(target_id);
    }

    // =========================
    // PUT /v1/identity/users/:id/status
    // =========================
    ApiOut update_user_status(const std::string& target_id, const std::string& new_status) {
        if (new_status != "active" && new_status != "disabled") {
            return {0, "invalid status (active|disabled)"};
        }

        try {
            pqxx::work w(db_.conn());
            w.exec_params("UPDATE users SET status=$1, updated_at=now() WHERE id=$2",
                          new_status, target_id);
            w.commit();
            return {1, "status updated", {{"status", new_status}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // DELETE /v1/identity/users/:id
    // =========================
    ApiOut delete_user(const std::string& target_id) {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params("DELETE FROM users WHERE id=$1", target_id);
            w.commit();

            if (r.affected_rows() == 0) return {0, "user not found"};
            return {1, "user deleted"};
        } catch (const std::exception& e) {
            return {0, std::string("delete failed: ") + e.what()};
        }
    }

    // =========================
    // GET /v1/identity/me/sessions
    // =========================
    ApiOut list_sessions(const std::string& user_id) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "SELECT id, ip, user_agent, created_at, "
                "exp, revoked_at IS NOT NULL as revoked "
                "FROM user_sessions WHERE user_id=$1 "
                "ORDER BY created_at DESC LIMIT 50",
                user_id
            );
            w.commit();

            nlohmann::json sessions = nlohmann::json::array();
            for (const auto& row : r) {
                nlohmann::json s;
                s["id"] = std::string(row[0].c_str());
                s["ip"] = row[1].is_null() ? "" : std::string(row[1].c_str());
                s["user_agent"] = row[2].is_null() ? "" : std::string(row[2].c_str());
                s["created_at"] = std::string(row[3].c_str());
                s["expires_at"] = row[4].is_null() ? "" : std::string(row[4].c_str());
                s["revoked"] = row[5].as<bool>();
                sessions.push_back(s);
            }

            return {1, "ok", {{"sessions", sessions}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/identity/me/sessions/:id/revoke
    // =========================
    ApiOut revoke_session(const std::string& user_id, const std::string& session_id) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "UPDATE user_sessions SET revoked_at=now() "
                "WHERE id=$1 AND user_id=$2 AND revoked_at IS NULL",
                session_id, user_id
            );
            w.commit();

            if (r.affected_rows() == 0) return {0, "session not found or already revoked"};
            return {1, "session revoked"};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/identity/me/sessions/revoke-all
    // =========================
    ApiOut revoke_all_sessions(const std::string& user_id) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "UPDATE user_sessions SET revoked_at=now() "
                "WHERE user_id=$1 AND revoked_at IS NULL",
                user_id
            );
            w.commit();

            return {1, "all sessions revoked", {{"count", (int)r.affected_rows()}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // GET /v1/identity/me/roles
    // =========================
    ApiOut get_my_roles(const std::string& user_id) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "SELECT r.name, r.description, ur.granted_at "
                "FROM user_roles ur JOIN roles r ON r.id=ur.role_id "
                "WHERE ur.user_id=$1 ORDER BY r.name",
                user_id
            );
            w.commit();

            nlohmann::json roles = nlohmann::json::array();
            for (const auto& row : r) {
                roles.push_back({
                    {"name", std::string(row[0].c_str())},
                    {"description", row[1].is_null() ? "" : std::string(row[1].c_str())},
                    {"granted_at", std::string(row[2].c_str())}
                });
            }

            return {1, "ok", {{"roles", roles}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/identity/users/:id/roles
    // =========================
    ApiOut assign_role(const std::string& target_id, const std::string& role_name,
                       const std::string& granted_by) {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params("SELECT id FROM roles WHERE name=$1", role_name);
            if (r.empty()) return {0, "role not found"};

            std::string role_id = r[0][0].c_str();

            w.exec_params(
                "INSERT INTO user_roles (user_id, role_id, granted_by) "
                "VALUES ($1, $2, $3) ON CONFLICT DO NOTHING",
                target_id, role_id, granted_by
            );
            w.commit();

            return {1, "role assigned", {{"role", role_name}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // DELETE /v1/identity/users/:id/roles/:role
    // =========================
    ApiOut revoke_role(const std::string& target_id, const std::string& role_name) {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params("SELECT id FROM roles WHERE name=$1", role_name);
            if (r.empty()) return {0, "role not found"};

            std::string role_id = r[0][0].c_str();

            auto d = w.exec_params(
                "DELETE FROM user_roles WHERE user_id=$1 AND role_id=$2",
                target_id, role_id
            );
            w.commit();

            if (d.affected_rows() == 0) return {0, "role not assigned"};
            return {1, "role revoked"};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // GET /v1/identity/me/login-history
    // =========================
    ApiOut login_history(const std::string& user_id, int limit_n) {
        if (user_id.empty()) return {0, "unauthorized"};
        if (limit_n < 1 || limit_n > 100) limit_n = 20;

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "SELECT ip, user_agent, method, success, failure_reason, created_at "
                "FROM login_history WHERE user_id=$1 "
                "ORDER BY created_at DESC LIMIT $2",
                user_id, limit_n
            );
            w.commit();

            nlohmann::json entries = nlohmann::json::array();
            for (const auto& row : r) {
                entries.push_back({
                    {"ip", row[0].is_null() ? "" : std::string(row[0].c_str())},
                    {"user_agent", row[1].is_null() ? "" : std::string(row[1].c_str())},
                    {"method", std::string(row[2].c_str())},
                    {"success", row[3].as<bool>()},
                    {"failure_reason", row[4].is_null() ? "" : std::string(row[4].c_str())},
                    {"created_at", std::string(row[5].c_str())}
                });
            }

            return {1, "ok", {{"history", entries}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // API Keys management
    // =========================
    ApiOut create_api_key(const std::string& user_id, const std::string& name,
                          const nlohmann::json& scopes) {
        if (user_id.empty()) return {0, "unauthorized"};
        if (name.empty()) return {0, "name required"};

        try {
            std::string raw_key = "sk_" + random_token(40);
            std::string key_hash = sha256_hex(raw_key);
            std::string key_prefix = raw_key.substr(0, 8);

            std::string scopes_pg = "{";
            if (scopes.is_array()) {
                for (size_t i = 0; i < scopes.size(); i++) {
                    if (i > 0) scopes_pg += ",";
                    scopes_pg += scopes[i].get<std::string>();
                }
            }
            scopes_pg += "}";

            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "INSERT INTO api_keys (user_id, name, key_hash, key_prefix, scopes) "
                "VALUES ($1, $2, $3, $4, $5::text[]) RETURNING id",
                user_id, name, key_hash, key_prefix, scopes_pg
            );
            w.commit();

            return {1, "api key created", {
                {"id", std::string(r[0][0].c_str())},
                {"key", raw_key},
                {"prefix", key_prefix},
                {"name", name}
            }};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    ApiOut list_api_keys(const std::string& user_id) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "SELECT id, name, key_prefix, scopes, last_used_at, expires_at, "
                "revoked_at IS NOT NULL as revoked, created_at "
                "FROM api_keys WHERE user_id=$1 ORDER BY created_at DESC",
                user_id
            );
            w.commit();

            nlohmann::json keys = nlohmann::json::array();
            for (const auto& row : r) {
                keys.push_back({
                    {"id", std::string(row[0].c_str())},
                    {"name", std::string(row[1].c_str())},
                    {"prefix", std::string(row[2].c_str())},
                    {"scopes", std::string(row[3].c_str())},
                    {"last_used_at", row[4].is_null() ? "" : std::string(row[4].c_str())},
                    {"expires_at", row[5].is_null() ? "" : std::string(row[5].c_str())},
                    {"revoked", row[6].as<bool>()},
                    {"created_at", std::string(row[7].c_str())}
                });
            }

            return {1, "ok", {{"api_keys", keys}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    ApiOut revoke_api_key(const std::string& user_id, const std::string& key_id) {
        if (user_id.empty()) return {0, "unauthorized"};

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "UPDATE api_keys SET revoked_at=now() "
                "WHERE id=$1 AND user_id=$2 AND revoked_at IS NULL",
                key_id, user_id
            );
            w.commit();

            if (r.affected_rows() == 0) return {0, "key not found or already revoked"};
            return {1, "api key revoked"};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

private:
    wsDbConfig& db_;
    const IdentityConfig& cfg_;
};

} // namespace schichtid
