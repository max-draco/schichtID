#pragma once
#include <ctime>
#include <string>

#include <pqxx/pqxx>
#include "../../../includes/libs/json.hpp"
#include <jwt-cpp/jwt.h>

#include "../config.h"
#include "../../../includes/wsDbConfig/wsDbConfig.h"

namespace schichtid {

struct AuditApiOut {
    int code{0};
    std::string message;
    nlohmann::json resource = nlohmann::json::object();
};

class AuditService {
public:
    AuditService(wsDbConfig& db, const AuditConfig& cfg) : db_(db), cfg_(cfg) {}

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
    // POST /v1/audit/log (internal - services fire-and-forget)
    // =========================
    AuditApiOut log_event(const nlohmann::json& in) {
        try {
            std::string event_type = in.value("event_type", "");
            if (event_type.empty()) return {0, "event_type required"};

            std::string user_id = in.value("user_id", "");
            std::string client_id = in.value("client_id", "");
            std::string ip = in.value("ip", "");
            std::string user_agent = in.value("user_agent", "");
            nlohmann::json details = in.value("details", nlohmann::json::object());

            pqxx::work w(db_.conn());
            w.exec_params(
                "INSERT INTO audit_logs (event_type, user_id, client_id, ip, user_agent, details) "
                "VALUES ($1, $2, $3, $4, $5, $6::jsonb)",
                event_type,
                user_id.empty() ? nullptr : user_id.c_str(),
                client_id.empty() ? nullptr : client_id.c_str(),
                ip.empty() ? nullptr : ip.c_str(),
                user_agent.empty() ? nullptr : user_agent.c_str(),
                details.dump()
            );
            w.commit();

            return {1, "logged"};
        } catch (const std::exception& e) {
            return {0, std::string("log failed: ") + e.what()};
        }
    }

    // =========================
    // GET /v1/audit/logs
    // =========================
    AuditApiOut query_logs(const std::string& event_type, const std::string& user_id,
                            const std::string& client_id, const std::string& from_date,
                            const std::string& to_date, int page, int page_size) {
        try {
            if (page < 1) page = 1;
            if (page_size < 1) page_size = cfg_.default_page_size;
            if (page_size > cfg_.max_page_size) page_size = cfg_.max_page_size;

            int offset = (page - 1) * page_size;

            pqxx::work w(db_.conn());

            std::string where = "WHERE 1=1";
            if (!event_type.empty()) where += " AND event_type=" + w.quote(event_type);
            if (!user_id.empty()) where += " AND user_id=" + w.quote(user_id) + "::uuid";
            if (!client_id.empty()) where += " AND client_id=" + w.quote(client_id) + "::uuid";
            if (!from_date.empty()) where += " AND created_at >= " + w.quote(from_date) + "::timestamptz";
            if (!to_date.empty()) where += " AND created_at <= " + w.quote(to_date) + "::timestamptz";

            auto count_r = w.exec("SELECT count(*) FROM audit_logs " + where);
            int total = count_r[0][0].as<int>();

            auto r = w.exec(
                "SELECT id, event_type, user_id, client_id, ip, user_agent, details, created_at "
                "FROM audit_logs " + where +
                " ORDER BY created_at DESC LIMIT " + std::to_string(page_size) +
                " OFFSET " + std::to_string(offset)
            );
            w.commit();

            nlohmann::json logs = nlohmann::json::array();
            for (const auto& row : r) {
                nlohmann::json entry;
                entry["id"] = std::string(row[0].c_str());
                entry["event_type"] = std::string(row[1].c_str());
                entry["user_id"] = row[2].is_null() ? "" : std::string(row[2].c_str());
                entry["client_id"] = row[3].is_null() ? "" : std::string(row[3].c_str());
                entry["ip"] = row[4].is_null() ? "" : std::string(row[4].c_str());
                entry["user_agent"] = row[5].is_null() ? "" : std::string(row[5].c_str());
                entry["details"] = row[6].is_null() ? nlohmann::json::object() : nlohmann::json::parse(row[6].c_str());
                entry["created_at"] = std::string(row[7].c_str());
                logs.push_back(entry);
            }

            return {1, "ok", {
                {"logs", logs},
                {"pagination", {
                    {"page", page},
                    {"page_size", page_size},
                    {"total", total},
                    {"total_pages", (total + page_size - 1) / page_size}
                }}
            }};
        } catch (const std::exception& e) {
            return {0, std::string("query failed: ") + e.what()};
        }
    }

    // =========================
    // GET /v1/audit/logs/:id
    // =========================
    AuditApiOut get_log(const std::string& log_id) {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "SELECT id, event_type, user_id, client_id, ip, user_agent, details, created_at "
                "FROM audit_logs WHERE id=$1",
                log_id
            );
            w.commit();

            if (r.empty()) return {0, "log not found"};

            nlohmann::json entry;
            entry["id"] = std::string(r[0][0].c_str());
            entry["event_type"] = std::string(r[0][1].c_str());
            entry["user_id"] = r[0][2].is_null() ? "" : std::string(r[0][2].c_str());
            entry["client_id"] = r[0][3].is_null() ? "" : std::string(r[0][3].c_str());
            entry["ip"] = r[0][4].is_null() ? "" : std::string(r[0][4].c_str());
            entry["user_agent"] = r[0][5].is_null() ? "" : std::string(r[0][5].c_str());
            entry["details"] = r[0][6].is_null() ? nlohmann::json::object() : nlohmann::json::parse(r[0][6].c_str());
            entry["created_at"] = std::string(r[0][7].c_str());

            return {1, "ok", {{"log", entry}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // GET /v1/audit/stats
    // =========================
    AuditApiOut get_stats(int days) {
        if (days < 1) days = 7;
        if (days > 365) days = 365;

        try {
            pqxx::work w(db_.conn());

            auto total_r = w.exec_params(
                "SELECT count(*) FROM audit_logs WHERE created_at > now() - interval '1 day' * $1",
                days
            );

            auto by_type = w.exec_params(
                "SELECT event_type, count(*) as cnt "
                "FROM audit_logs WHERE created_at > now() - interval '1 day' * $1 "
                "GROUP BY event_type ORDER BY cnt DESC LIMIT 20",
                days
            );

            auto by_day = w.exec_params(
                "SELECT date_trunc('day', created_at)::date as day, count(*) as cnt "
                "FROM audit_logs WHERE created_at > now() - interval '1 day' * $1 "
                "GROUP BY day ORDER BY day DESC",
                days
            );

            w.commit();

            nlohmann::json type_counts = nlohmann::json::array();
            for (const auto& row : by_type) {
                type_counts.push_back({
                    {"event_type", std::string(row[0].c_str())},
                    {"count", row[1].as<int>()}
                });
            }

            nlohmann::json daily_counts = nlohmann::json::array();
            for (const auto& row : by_day) {
                daily_counts.push_back({
                    {"date", std::string(row[0].c_str())},
                    {"count", row[1].as<int>()}
                });
            }

            return {1, "ok", {
                {"total", total_r[0][0].as<int>()},
                {"period_days", days},
                {"by_event_type", type_counts},
                {"by_day", daily_counts}
            }};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/audit/purge
    // =========================
    AuditApiOut purge(int older_than_days) {
        if (older_than_days < 1) older_than_days = cfg_.retention_days;

        try {
            pqxx::work w(db_.conn());
            auto r = w.exec_params(
                "DELETE FROM audit_logs WHERE created_at < now() - interval '1 day' * $1",
                older_than_days
            );
            w.commit();

            return {1, "purged", {
                {"deleted", (int)r.affected_rows()},
                {"older_than_days", older_than_days}
            }};
        } catch (const std::exception& e) {
            return {0, std::string("purge failed: ") + e.what()};
        }
    }

    // =========================
    // GET /v1/audit/event-types
    // =========================
    AuditApiOut list_event_types() {
        try {
            pqxx::work w(db_.conn());
            auto r = w.exec(
                "SELECT DISTINCT event_type, count(*) as cnt "
                "FROM audit_logs GROUP BY event_type ORDER BY cnt DESC"
            );
            w.commit();

            nlohmann::json types = nlohmann::json::array();
            for (const auto& row : r) {
                types.push_back({
                    {"event_type", std::string(row[0].c_str())},
                    {"count", row[1].as<int>()}
                });
            }

            return {1, "ok", {{"event_types", types}}};
        } catch (const std::exception& e) {
            return {0, std::string("failed: ") + e.what()};
        }
    }

private:
    wsDbConfig& db_;
    const AuditConfig& cfg_;
};

} // namespace schichtid
