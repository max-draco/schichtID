#pragma once
#include <chrono>
#include <string>
#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"
#include "config.h"
#include "services/oauth_service.h"

namespace schichtid {

inline long long oauth_ts_now() {
    auto now = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
}

inline void oauth_add_cors(crow::response& res, const OAuthConfig& cfg) {
    res.add_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
    res.add_header("Access-Control-Allow-Headers", "Content-Type, Authorization");
    if (cfg.cors_credentials) res.add_header("Access-Control-Allow-Credentials", "true");
}

inline crow::response oauth_json_ok(const OAuthConfig& cfg, const nlohmann::json& body, int status=200) {
    crow::response res(status);
    oauth_add_cors(res, cfg);
    res.set_header("Content-Type", "application/json");
    res.write(body.dump());
    return res;
}

inline nlohmann::json oauth_wrap(int code, const std::string& msg, const nlohmann::json& resource) {
    return {
        {"response", {
            {"code", code},
            {"payload", {
                {"message", msg},
                {"timestamp", std::to_string(oauth_ts_now())},
                {"resource", resource}
            }}
        }}
    };
}

inline std::string oauth_get_bearer(const crow::request& req) {
    std::string auth = req.get_header_value("Authorization");
    if (auth.rfind("Bearer ", 0) == 0) return auth;
    return "";
}

inline void register_oauth_routes(crow::SimpleApp& app, OAuthService& svc,
                                   const OAuthConfig& cfg) {

    app.route_dynamic("/<path>")
        .methods(crow::HTTPMethod::OPTIONS)
        ([&](const crow::request&, std::string){
            crow::response res(204);
            oauth_add_cors(res, cfg);
            return res;
        });

    CROW_ROUTE(app, "/health").methods(crow::HTTPMethod::GET)
    ([&]() {
        return oauth_json_ok(cfg, oauth_wrap(1, "ok", {{"service","schichtid-oauth"}}));
    });

    // OpenID Configuration (PUBLIC)
    CROW_ROUTE(app, "/.well-known/openid-configuration").methods(crow::HTTPMethod::GET)
    ([&]() {
        auto out = svc.openid_configuration();
        crow::response res(200);
        res.set_header("Content-Type", "application/json");
        res.write(out.resource.dump());
        return res;
    });

    // =========================
    // Client management (admin)
    // =========================
    CROW_ROUTE(app, "/v1/oauth/clients").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            std::string uid = svc.verify_token(oauth_get_bearer(req));
            if (uid.empty()) return oauth_json_ok(cfg, oauth_wrap(0, "unauthorized", nlohmann::json::object()), 401);
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.create_client(in);
            return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource), out.code ? 201 : 400);
        } catch (const std::exception& e) {
            return oauth_json_ok(cfg, oauth_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    CROW_ROUTE(app, "/v1/oauth/clients").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(oauth_get_bearer(req));
        if (uid.empty()) return oauth_json_ok(cfg, oauth_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.list_clients();
        return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource));
    });

    CROW_ROUTE(app, "/v1/oauth/clients/<string>").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req, std::string client_id) {
        std::string uid = svc.verify_token(oauth_get_bearer(req));
        if (uid.empty()) return oauth_json_ok(cfg, oauth_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.get_client(client_id);
        return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource), out.code ? 200 : 404);
    });

    CROW_ROUTE(app, "/v1/oauth/clients/<string>/disable").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req, std::string client_id) {
        std::string uid = svc.verify_token(oauth_get_bearer(req));
        if (uid.empty()) return oauth_json_ok(cfg, oauth_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.disable_client(client_id);
        return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
    });

    CROW_ROUTE(app, "/v1/oauth/clients/<string>/enable").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req, std::string client_id) {
        std::string uid = svc.verify_token(oauth_get_bearer(req));
        if (uid.empty()) return oauth_json_ok(cfg, oauth_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.enable_client(client_id);
        return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
    });

    CROW_ROUTE(app, "/v1/oauth/clients/<string>").methods(crow::HTTPMethod::DELETE)
    ([&](const crow::request& req, std::string client_id) {
        std::string uid = svc.verify_token(oauth_get_bearer(req));
        if (uid.empty()) return oauth_json_ok(cfg, oauth_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.delete_client(client_id);
        return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
    });

    // =========================
    // Scopes
    // =========================
    CROW_ROUTE(app, "/v1/oauth/scopes").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(oauth_get_bearer(req));
        if (uid.empty()) return oauth_json_ok(cfg, oauth_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.list_scopes();
        return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource));
    });

    CROW_ROUTE(app, "/v1/oauth/scopes").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            std::string uid = svc.verify_token(oauth_get_bearer(req));
            if (uid.empty()) return oauth_json_ok(cfg, oauth_wrap(0, "unauthorized", nlohmann::json::object()), 401);
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.create_scope(in.value("scope", ""), in.value("description", ""));
            return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource), out.code ? 201 : 400);
        } catch (const std::exception& e) {
            return oauth_json_ok(cfg, oauth_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    CROW_ROUTE(app, "/v1/oauth/scopes/<string>").methods(crow::HTTPMethod::DELETE)
    ([&](const crow::request& req, std::string scope) {
        std::string uid = svc.verify_token(oauth_get_bearer(req));
        if (uid.empty()) return oauth_json_ok(cfg, oauth_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.delete_scope(scope);
        return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource), out.code ? 200 : 404);
    });

    // =========================
    // Authorization / Token endpoints
    // =========================
    CROW_ROUTE(app, "/oauth/authorize").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            std::string uid = svc.verify_token(oauth_get_bearer(req));
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.authorize(uid, in);
            return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
        } catch (const std::exception& e) {
            return oauth_json_ok(cfg, oauth_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    CROW_ROUTE(app, "/oauth/token").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.token_exchange(in);
            return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
        } catch (const std::exception& e) {
            return oauth_json_ok(cfg, oauth_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    CROW_ROUTE(app, "/oauth/revoke").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.revoke_token(in.value("token", ""));
            return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource));
        } catch (const std::exception& e) {
            return oauth_json_ok(cfg, oauth_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    // Device flow
    CROW_ROUTE(app, "/oauth/device/authorize").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.device_authorize(in);
            return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
        } catch (const std::exception& e) {
            return oauth_json_ok(cfg, oauth_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    CROW_ROUTE(app, "/v1/oauth/device/approve").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            std::string uid = svc.verify_token(oauth_get_bearer(req));
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.device_approve(uid, in.value("user_code", ""));
            return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
        } catch (const std::exception& e) {
            return oauth_json_ok(cfg, oauth_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    // Consents
    CROW_ROUTE(app, "/v1/oauth/consents").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(oauth_get_bearer(req));
        auto out = svc.list_consents(uid);
        return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource), out.code ? 200 : 401);
    });

    CROW_ROUTE(app, "/v1/oauth/consents/<string>").methods(crow::HTTPMethod::DELETE)
    ([&](const crow::request& req, std::string client_id) {
        std::string uid = svc.verify_token(oauth_get_bearer(req));
        auto out = svc.revoke_consent(uid, client_id);
        return oauth_json_ok(cfg, oauth_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
    });
}

} // namespace schichtid
