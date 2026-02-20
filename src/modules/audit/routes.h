#pragma once
#include <chrono>
#include <string>
#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"
#include "config.h"
#include "services/audit_service.h"

namespace schichtid {

inline long long audit_ts_now() {
    auto now = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
}

inline void audit_add_cors(crow::response& res, const AuditConfig& cfg) {
    res.add_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
    res.add_header("Access-Control-Allow-Headers", "Content-Type, Authorization");
    if (cfg.cors_credentials) res.add_header("Access-Control-Allow-Credentials", "true");
}

inline crow::response audit_json_ok(const AuditConfig& cfg, const nlohmann::json& body, int status=200) {
    crow::response res(status);
    audit_add_cors(res, cfg);
    res.set_header("Content-Type", "application/json");
    res.write(body.dump());
    return res;
}

inline nlohmann::json audit_wrap(int code, const std::string& msg, const nlohmann::json& resource) {
    return {
        {"response", {
            {"code", code},
            {"payload", {
                {"message", msg},
                {"timestamp", std::to_string(audit_ts_now())},
                {"resource", resource}
            }}
        }}
    };
}

inline std::string audit_get_bearer(const crow::request& req) {
    std::string auth = req.get_header_value("Authorization");
    if (auth.rfind("Bearer ", 0) == 0) return auth;
    return "";
}

inline void register_audit_routes(crow::SimpleApp& app, AuditService& svc,
                                   const AuditConfig& cfg) {

    app.route_dynamic("/<path>")
        .methods(crow::HTTPMethod::OPTIONS)
        ([&](const crow::request&, std::string){
            crow::response res(204);
            audit_add_cors(res, cfg);
            return res;
        });

    CROW_ROUTE(app, "/health").methods(crow::HTTPMethod::GET)
    ([&]() {
        return audit_json_ok(cfg, audit_wrap(1, "ok", {{"service","schichtid-audit"}}));
    });

    // POST /v1/audit/log (internal - no auth required for inter-service calls)
    CROW_ROUTE(app, "/v1/audit/log").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.log_event(in);
            return audit_json_ok(cfg, audit_wrap(out.code, out.message, out.resource), out.code ? 201 : 400);
        } catch (const std::exception& e) {
            return audit_json_ok(cfg, audit_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    // GET /v1/audit/logs (admin)
    CROW_ROUTE(app, "/v1/audit/logs").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(audit_get_bearer(req));
        if (uid.empty()) return audit_json_ok(cfg, audit_wrap(0, "unauthorized", nlohmann::json::object()), 401);

        auto url_params = crow::query_string(req.url_params);
        std::string event_type, user_id, client_id, from_date, to_date;
        int page = 1, page_size = cfg.default_page_size;

        if (url_params.get("event_type")) event_type = url_params.get("event_type");
        if (url_params.get("user_id")) user_id = url_params.get("user_id");
        if (url_params.get("client_id")) client_id = url_params.get("client_id");
        if (url_params.get("from")) from_date = url_params.get("from");
        if (url_params.get("to")) to_date = url_params.get("to");
        if (url_params.get("page")) page = std::stoi(url_params.get("page"));
        if (url_params.get("page_size")) page_size = std::stoi(url_params.get("page_size"));

        auto out = svc.query_logs(event_type, user_id, client_id, from_date, to_date, page, page_size);
        return audit_json_ok(cfg, audit_wrap(out.code, out.message, out.resource));
    });

    // GET /v1/audit/logs/<string>
    CROW_ROUTE(app, "/v1/audit/logs/<string>").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req, std::string log_id) {
        std::string uid = svc.verify_token(audit_get_bearer(req));
        if (uid.empty()) return audit_json_ok(cfg, audit_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.get_log(log_id);
        return audit_json_ok(cfg, audit_wrap(out.code, out.message, out.resource), out.code ? 200 : 404);
    });

    // GET /v1/audit/stats
    CROW_ROUTE(app, "/v1/audit/stats").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(audit_get_bearer(req));
        if (uid.empty()) return audit_json_ok(cfg, audit_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto url_params = crow::query_string(req.url_params);
        int days = 7;
        if (url_params.get("days")) days = std::stoi(url_params.get("days"));
        auto out = svc.get_stats(days);
        return audit_json_ok(cfg, audit_wrap(out.code, out.message, out.resource));
    });

    // GET /v1/audit/event-types
    CROW_ROUTE(app, "/v1/audit/event-types").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(audit_get_bearer(req));
        if (uid.empty()) return audit_json_ok(cfg, audit_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.list_event_types();
        return audit_json_ok(cfg, audit_wrap(out.code, out.message, out.resource));
    });

    // POST /v1/audit/purge (admin)
    CROW_ROUTE(app, "/v1/audit/purge").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            std::string uid = svc.verify_token(audit_get_bearer(req));
            if (uid.empty()) return audit_json_ok(cfg, audit_wrap(0, "unauthorized", nlohmann::json::object()), 401);
            auto in = nlohmann::json::parse(req.body.empty() ? "{}" : req.body);
            int days = in.value("older_than_days", cfg.retention_days);
            auto out = svc.purge(days);
            return audit_json_ok(cfg, audit_wrap(out.code, out.message, out.resource));
        } catch (const std::exception& e) {
            return audit_json_ok(cfg, audit_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });
}

} // namespace schichtid
