#pragma once
#include <chrono>
#include <string>
#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"
#include "config.h"
#include "services/keys_service.h"

namespace schichtid {

inline long long keys_ts_now() {
    auto now = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
}

inline void keys_add_cors(crow::response& res, const KeysConfig& cfg) {
    res.add_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
    res.add_header("Access-Control-Allow-Headers", "Content-Type, Authorization");
    if (cfg.cors_credentials) res.add_header("Access-Control-Allow-Credentials", "true");
}

inline crow::response keys_json_ok(const KeysConfig& cfg, const nlohmann::json& body, int status=200) {
    crow::response res(status);
    keys_add_cors(res, cfg);
    res.set_header("Content-Type", "application/json");
    res.write(body.dump());
    return res;
}

inline nlohmann::json keys_wrap(int code, const std::string& msg, const nlohmann::json& resource) {
    return {
        {"response", {
            {"code", code},
            {"payload", {
                {"message", msg},
                {"timestamp", std::to_string(keys_ts_now())},
                {"resource", resource}
            }}
        }}
    };
}

inline std::string keys_get_bearer(const crow::request& req) {
    std::string auth = req.get_header_value("Authorization");
    if (auth.rfind("Bearer ", 0) == 0) return auth;
    return "";
}

inline void register_keys_routes(crow::SimpleApp& app, KeysService& svc,
                                  const KeysConfig& cfg) {

    app.route_dynamic("/<path>")
        .methods(crow::HTTPMethod::OPTIONS)
        ([&](const crow::request&, std::string){
            crow::response res(204);
            keys_add_cors(res, cfg);
            return res;
        });

    CROW_ROUTE(app, "/health").methods(crow::HTTPMethod::GET)
    ([&]() {
        return keys_json_ok(cfg, keys_wrap(1, "ok", {{"service","schichtid-keys"}}));
    });

    // PUBLIC: JWKS endpoint
    CROW_ROUTE(app, "/.well-known/jwks.json").methods(crow::HTTPMethod::GET)
    ([&]() {
        auto out = svc.get_jwks();
        // Return raw JWKS format (not wrapped)
        crow::response res(200);
        res.set_header("Content-Type", "application/json");
        res.set_header("Cache-Control", "public, max-age=3600");
        res.write(out.resource.dump());
        return res;
    });

    // GET /v1/keys (admin)
    CROW_ROUTE(app, "/v1/keys").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(keys_get_bearer(req));
        if (uid.empty()) return keys_json_ok(cfg, keys_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.list_keys();
        return keys_json_ok(cfg, keys_wrap(out.code, out.message, out.resource));
    });

    // GET /v1/keys/active
    CROW_ROUTE(app, "/v1/keys/active").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(keys_get_bearer(req));
        if (uid.empty()) return keys_json_ok(cfg, keys_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.get_active_key();
        return keys_json_ok(cfg, keys_wrap(out.code, out.message, out.resource));
    });

    // POST /v1/keys/rotate
    CROW_ROUTE(app, "/v1/keys/rotate").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(keys_get_bearer(req));
        if (uid.empty()) return keys_json_ok(cfg, keys_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.rotate_key();
        return keys_json_ok(cfg, keys_wrap(out.code, out.message, out.resource), out.code ? 201 : 500);
    });

    // POST /v1/keys/<string>/retire
    CROW_ROUTE(app, "/v1/keys/<string>/retire").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req, std::string kid) {
        std::string uid = svc.verify_token(keys_get_bearer(req));
        if (uid.empty()) return keys_json_ok(cfg, keys_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.retire_key(kid);
        return keys_json_ok(cfg, keys_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
    });

    // DELETE /v1/keys/<string>
    CROW_ROUTE(app, "/v1/keys/<string>").methods(crow::HTTPMethod::DELETE)
    ([&](const crow::request& req, std::string kid) {
        std::string uid = svc.verify_token(keys_get_bearer(req));
        if (uid.empty()) return keys_json_ok(cfg, keys_wrap(0, "unauthorized", nlohmann::json::object()), 401);
        auto out = svc.delete_key(kid);
        return keys_json_ok(cfg, keys_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
    });
}

} // namespace schichtid
