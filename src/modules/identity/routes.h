#pragma once
#include <chrono>
#include <string>
#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"
#include "config.h"
#include "services/identity_service.h"

namespace schichtid {

inline long long id_ts_now() {
    auto now = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
}

inline void id_add_cors(crow::response& res, const IdentityConfig& cfg) {
    res.add_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
    res.add_header("Access-Control-Allow-Headers", "Content-Type, Authorization");
    if (cfg.cors_credentials) res.add_header("Access-Control-Allow-Credentials", "true");
}

inline crow::response id_json_ok(const IdentityConfig& cfg, const nlohmann::json& body, int status=200) {
    crow::response res(status);
    id_add_cors(res, cfg);
    res.set_header("Content-Type", "application/json");
    res.write(body.dump());
    return res;
}

inline nlohmann::json id_wrap(int code, const std::string& msg, const nlohmann::json& resource) {
    return {
        {"response", {
            {"code", code},
            {"payload", {
                {"message", msg},
                {"timestamp", std::to_string(id_ts_now())},
                {"resource", resource}
            }}
        }}
    };
}

inline std::string get_bearer(const crow::request& req) {
    std::string auth = req.get_header_value("Authorization");
    if (auth.rfind("Bearer ", 0) == 0) return auth;
    return "";
}

inline void register_identity_routes(crow::SimpleApp& app, IdentityService& svc,
                                      const IdentityConfig& cfg) {

    // OPTIONS
    app.route_dynamic("/<path>")
        .methods(crow::HTTPMethod::OPTIONS)
        ([&](const crow::request&, std::string){
            crow::response res(204);
            id_add_cors(res, cfg);
            return res;
        });

    // Health
    CROW_ROUTE(app, "/health").methods(crow::HTTPMethod::GET)
    ([&]() {
        return id_json_ok(cfg, id_wrap(1, "ok", {{"service","schichtid-identity"}}));
    });

    // GET /v1/identity/me
    CROW_ROUTE(app, "/v1/identity/me").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(get_bearer(req));
        auto out = svc.get_me(uid);
        return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 401);
    });

    // PUT /v1/identity/me
    CROW_ROUTE(app, "/v1/identity/me").methods(crow::HTTPMethod::PUT)
    ([&](const crow::request& req) {
        try {
            std::string uid = svc.verify_token(get_bearer(req));
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.update_me(uid, in);
            return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
        } catch (const std::exception& e) {
            return id_json_ok(cfg, id_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    // GET /v1/identity/me/sessions
    CROW_ROUTE(app, "/v1/identity/me/sessions").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(get_bearer(req));
        auto out = svc.list_sessions(uid);
        return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 401);
    });

    // POST /v1/identity/me/sessions/<string>/revoke
    CROW_ROUTE(app, "/v1/identity/me/sessions/<string>/revoke").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req, std::string session_id) {
        std::string uid = svc.verify_token(get_bearer(req));
        auto out = svc.revoke_session(uid, session_id);
        return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
    });

    // POST /v1/identity/me/sessions/revoke-all
    CROW_ROUTE(app, "/v1/identity/me/sessions/revoke-all").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(get_bearer(req));
        auto out = svc.revoke_all_sessions(uid);
        return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
    });

    // GET /v1/identity/me/roles
    CROW_ROUTE(app, "/v1/identity/me/roles").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(get_bearer(req));
        auto out = svc.get_my_roles(uid);
        return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 401);
    });

    // GET /v1/identity/me/login-history
    CROW_ROUTE(app, "/v1/identity/me/login-history").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(get_bearer(req));
        auto url_params = crow::query_string(req.url_params);
        int limit = 20;
        if (url_params.get("limit")) limit = std::stoi(url_params.get("limit"));
        auto out = svc.login_history(uid, limit);
        return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 401);
    });

    // API Keys
    // POST /v1/identity/me/api-keys
    CROW_ROUTE(app, "/v1/identity/me/api-keys").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            std::string uid = svc.verify_token(get_bearer(req));
            auto in = nlohmann::json::parse(req.body);
            std::string name = in.value("name", "");
            auto scopes = in.value("scopes", nlohmann::json::array());
            auto out = svc.create_api_key(uid, name, scopes);
            return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 201 : 400);
        } catch (const std::exception& e) {
            return id_json_ok(cfg, id_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    // GET /v1/identity/me/api-keys
    CROW_ROUTE(app, "/v1/identity/me/api-keys").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(get_bearer(req));
        auto out = svc.list_api_keys(uid);
        return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 401);
    });

    // DELETE /v1/identity/me/api-keys/<string>
    CROW_ROUTE(app, "/v1/identity/me/api-keys/<string>").methods(crow::HTTPMethod::DELETE)
    ([&](const crow::request& req, std::string key_id) {
        std::string uid = svc.verify_token(get_bearer(req));
        auto out = svc.revoke_api_key(uid, key_id);
        return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
    });

    // Admin routes
    // GET /v1/identity/users
    CROW_ROUTE(app, "/v1/identity/users").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(get_bearer(req));
        if (uid.empty()) return id_json_ok(cfg, id_wrap(0, "unauthorized", nlohmann::json::object()), 401);

        auto url_params = crow::query_string(req.url_params);
        int page = 1, page_size = cfg.default_page_size;
        std::string status_filter, search;
        if (url_params.get("page")) page = std::stoi(url_params.get("page"));
        if (url_params.get("page_size")) page_size = std::stoi(url_params.get("page_size"));
        if (url_params.get("status")) status_filter = url_params.get("status");
        if (url_params.get("search")) search = url_params.get("search");

        auto out = svc.list_users(page, page_size, status_filter, search);
        return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource));
    });

    // GET /v1/identity/users/<string>
    CROW_ROUTE(app, "/v1/identity/users/<string>").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req, std::string target_id) {
        std::string uid = svc.verify_token(get_bearer(req));
        if (uid.empty()) return id_json_ok(cfg, id_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.get_user(target_id);
        return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 404);
    });

    // PUT /v1/identity/users/<string>/status
    CROW_ROUTE(app, "/v1/identity/users/<string>/status").methods(crow::HTTPMethod::PUT)
    ([&](const crow::request& req, std::string target_id) {
        try {
            std::string uid = svc.verify_token(get_bearer(req));
            if (uid.empty()) return id_json_ok(cfg, id_wrap(0, "unauthorized", nlohmann::json::object()), 401);
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.update_user_status(target_id, in.value("status", ""));
            return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
        } catch (const std::exception& e) {
            return id_json_ok(cfg, id_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    // DELETE /v1/identity/users/<string>
    CROW_ROUTE(app, "/v1/identity/users/<string>").methods(crow::HTTPMethod::DELETE)
    ([&](const crow::request& req, std::string target_id) {
        std::string uid = svc.verify_token(get_bearer(req));
        if (uid.empty()) return id_json_ok(cfg, id_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.delete_user(target_id);
        return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 404);
    });

    // POST /v1/identity/users/<string>/roles
    CROW_ROUTE(app, "/v1/identity/users/<string>/roles").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req, std::string target_id) {
        try {
            std::string uid = svc.verify_token(get_bearer(req));
            if (uid.empty()) return id_json_ok(cfg, id_wrap(0, "unauthorized", nlohmann::json::object()), 401);
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.assign_role(target_id, in.value("role", ""), uid);
            return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
        } catch (const std::exception& e) {
            return id_json_ok(cfg, id_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    // DELETE /v1/identity/users/<string>/roles/<string>
    CROW_ROUTE(app, "/v1/identity/users/<string>/roles/<string>").methods(crow::HTTPMethod::DELETE)
    ([&](const crow::request& req, std::string target_id, std::string role_name) {
        std::string uid = svc.verify_token(get_bearer(req));
        if (uid.empty()) return id_json_ok(cfg, id_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.revoke_role(target_id, role_name);
        return id_json_ok(cfg, id_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
    });
}

} // namespace schichtid
