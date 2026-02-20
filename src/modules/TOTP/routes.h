#pragma once
#include <chrono>
#include <string>
#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"
#include "config.h"
#include "services/totp_service.h"

namespace schichtid {

inline long long totp_ts_now() {
    auto now = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
}

inline void totp_add_cors(crow::response& res, const TotpConfig& cfg) {
    res.add_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
    res.add_header("Access-Control-Allow-Headers", "Content-Type, Authorization");
    if (cfg.cors_credentials) res.add_header("Access-Control-Allow-Credentials", "true");
}

inline crow::response totp_json_ok(const TotpConfig& cfg, const nlohmann::json& body, int status=200) {
    crow::response res(status);
    totp_add_cors(res, cfg);
    res.set_header("Content-Type", "application/json");
    res.write(body.dump());
    return res;
}

inline nlohmann::json totp_wrap(int code, const std::string& msg, const nlohmann::json& resource) {
    return {
        {"response", {
            {"code", code},
            {"payload", {
                {"message", msg},
                {"timestamp", std::to_string(totp_ts_now())},
                {"resource", resource}
            }}
        }}
    };
}

inline std::string totp_get_bearer(const crow::request& req) {
    std::string auth = req.get_header_value("Authorization");
    if (auth.rfind("Bearer ", 0) == 0) return auth;
    return "";
}

inline void register_totp_routes(crow::SimpleApp& app, TotpService& svc,
                                  const TotpConfig& cfg) {

    app.route_dynamic("/<path>")
        .methods(crow::HTTPMethod::OPTIONS)
        ([&](const crow::request&, std::string){
            crow::response res(204);
            totp_add_cors(res, cfg);
            return res;
        });

    CROW_ROUTE(app, "/health").methods(crow::HTTPMethod::GET)
    ([&]() {
        return totp_json_ok(cfg, totp_wrap(1, "ok", {{"service","schichtid-totp"}}));
    });

    // GET /v1/totp/status
    CROW_ROUTE(app, "/v1/totp/status").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(totp_get_bearer(req));
        auto out = svc.get_status(uid);
        return totp_json_ok(cfg, totp_wrap(out.code, out.message, out.resource), out.code ? 200 : 401);
    });

    // POST /v1/totp/enroll
    CROW_ROUTE(app, "/v1/totp/enroll").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(totp_get_bearer(req));
        auto out = svc.enroll(uid);
        return totp_json_ok(cfg, totp_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
    });

    // POST /v1/totp/verify
    CROW_ROUTE(app, "/v1/totp/verify").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            std::string uid = svc.verify_token(totp_get_bearer(req));
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.verify(uid, in.value("code", ""));
            return totp_json_ok(cfg, totp_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
        } catch (const std::exception& e) {
            return totp_json_ok(cfg, totp_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    // POST /v1/totp/verify-recovery
    CROW_ROUTE(app, "/v1/totp/verify-recovery").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            std::string uid = svc.verify_token(totp_get_bearer(req));
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.verify_recovery(uid, in.value("code", ""));
            return totp_json_ok(cfg, totp_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
        } catch (const std::exception& e) {
            return totp_json_ok(cfg, totp_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    // POST /v1/totp/disable
    CROW_ROUTE(app, "/v1/totp/disable").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            std::string uid = svc.verify_token(totp_get_bearer(req));
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.disable(uid, in.value("code", ""));
            return totp_json_ok(cfg, totp_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
        } catch (const std::exception& e) {
            return totp_json_ok(cfg, totp_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    // GET /v1/totp/recovery-codes-remaining
    CROW_ROUTE(app, "/v1/totp/recovery-codes-remaining").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string uid = svc.verify_token(totp_get_bearer(req));
        auto out = svc.recovery_codes_remaining(uid);
        return totp_json_ok(cfg, totp_wrap(out.code, out.message, out.resource), out.code ? 200 : 401);
    });

    // POST /v1/totp/regenerate-recovery
    CROW_ROUTE(app, "/v1/totp/regenerate-recovery").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            std::string uid = svc.verify_token(totp_get_bearer(req));
            auto in = nlohmann::json::parse(req.body);
            auto out = svc.regenerate_recovery(uid, in.value("code", ""));
            return totp_json_ok(cfg, totp_wrap(out.code, out.message, out.resource), out.code ? 200 : 400);
        } catch (const std::exception& e) {
            return totp_json_ok(cfg, totp_wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });
}

} // namespace schichtid
