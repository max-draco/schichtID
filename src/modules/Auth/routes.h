#pragma once
#include <chrono>
#include <string>
#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"
#include "config.h"
#include "services/auth_service.h"

namespace schichtid {

inline long long ts_now() {
    auto now = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
}

inline void add_cors(crow::response& res, const AuthConfig& cfg) {
    res.add_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
    res.add_header("Access-Control-Allow-Headers", "Content-Type, Authorization");
    if (cfg.cors_credentials) res.add_header("Access-Control-Allow-Credentials", "true");
    // If you want strict origin reflection, implement it here; for now set a fixed list in Nginx ideally.
}

inline crow::response json_ok(const AuthConfig& cfg, const nlohmann::json& body, int status=200) {
    crow::response res(status);
    add_cors(res, cfg);
    res.set_header("Content-Type", "application/json");
    res.write(body.dump());
    return res;
}

inline nlohmann::json wrap(int code, const std::string& msg, const nlohmann::json& resource) {
    return {
        {"response", {
            {"code", code},
            {"payload", {
                {"message", msg},
                {"timestamp", std::to_string(ts_now())},
                {"resource", resource}
            }}
        }}
    };
}

inline std::string get_cookie(const crow::request& req, const std::string& name) {
    const std::string cookie = req.get_header_value("Cookie");
    if (cookie.empty()) return "";
    const std::string needle = name + "=";
    auto pos = cookie.find(needle);
    if (pos == std::string::npos) return "";
    pos += needle.size();
    auto end = cookie.find(";", pos);
    return cookie.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
}

inline void set_cookie(crow::response& res, const AuthConfig& cfg, const std::string& value) {
    std::string c = cfg.cookie_name + "=" + value +
        "; Path=/; Domain=" + cfg.cookie_domain +
        "; Max-Age=" + std::to_string(cfg.session_ttl_seconds) +
        (cfg.cookie_http_only ? "; HttpOnly" : "") +
        (cfg.cookie_secure ? "; Secure" : "") +
        "; SameSite=" + cfg.cookie_same_site;
    res.add_header("Set-Cookie", c);
}

inline void clear_cookie(crow::response& res, const AuthConfig& cfg) {
    std::string c = cfg.cookie_name + "=; Path=/; Domain=" + cfg.cookie_domain + "; Max-Age=0; HttpOnly; Secure; SameSite=" + cfg.cookie_same_site;
    res.add_header("Set-Cookie", c);
}

inline void register_auth_routes(crow::SimpleApp& app, AuthService& auth, const AuthConfig& cfg) {

    // global OPTIONS (all routes)
    app.route_dynamic("/<path>")
        .methods(crow::HTTPMethod::OPTIONS)
        ([&](const crow::request&, std::string){
            crow::response res(204);
            add_cors(res, cfg);
            return res;
        });

    CROW_ROUTE(app, "/health").methods(crow::HTTPMethod::GET)
    ([&]() {
        return json_ok(cfg, wrap(1, "ok", {{"service","schichtid-auth"}}));
    });

    CROW_ROUTE(app, "/v1/auth/challenge").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            auto in = nlohmann::json::parse(req.body);
            auto out = auth.challenge(in, req.remote_ip_address);
            return json_ok(cfg, wrap(out.code, out.message, out.resource), 200);
        } catch (const std::exception& e) {
            return json_ok(cfg, wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    CROW_ROUTE(app, "/v1/auth/verify").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            auto in = nlohmann::json::parse(req.body);
            auto out = auth.verify(in, req.remote_ip_address);

            crow::response res = json_ok(cfg, wrap(out.code, out.message, out.resource), 200);

            // If auth.verify returned session_cookie, set it as cookie header
            if (out.resource.contains("session_cookie")) {
                std::string cookie_value = out.resource["session_cookie"].get<std::string>();

                // remove cookie from JSON response
                nlohmann::json cleaned = out.resource;
                cleaned.erase("session_cookie");

                res.body = wrap(out.code, out.message, cleaned).dump();
                set_cookie(res, cfg, cookie_value);
            }
            return res;

        } catch (const std::exception& e) {
            return json_ok(cfg, wrap(0, std::string("bad request: ")+e.what(), nlohmann::json::object()), 400);
        }
    });

    CROW_ROUTE(app, "/v1/auth/session").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string cookie = get_cookie(req, cfg.cookie_name);
        auto out = auth.session(cookie);
        return json_ok(cfg, wrap(out.code, out.message, out.resource), 200);
    });

    CROW_ROUTE(app, "/v1/auth/logout").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        std::string cookie = get_cookie(req, cfg.cookie_name);
        auto out = auth.logout(cookie);

        crow::response res = json_ok(cfg, wrap(out.code, out.message, out.resource), 200);
        clear_cookie(res, cfg);
        return res;
    });

    // =============================================================
    // Social Login — called by login_service after OAuth callback
    // POST /v1/auth/social/link
    // =============================================================
    CROW_ROUTE(app, "/v1/auth/social/link").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            auto in  = nlohmann::json::parse(req.body);
            auto out = auth.social_link(in, req.remote_ip_address);
            crow::response res = json_ok(cfg, wrap(out.code, out.message, out.resource), 200);
            if (out.code == 1 && out.resource.contains("session_cookie")) {
                std::string cv = out.resource["session_cookie"].get<std::string>();
                nlohmann::json cleaned = out.resource;
                cleaned.erase("session_cookie");
                res.body = wrap(out.code, out.message, cleaned).dump();
                set_cookie(res, cfg, cv);
            }
            return res;
        } catch (const std::exception& e) {
            return json_ok(cfg, wrap(0, std::string("bad request: ") + e.what(),
                           nlohmann::json::object()), 400);
        }
    });

    // List active providers
    CROW_ROUTE(app, "/v1/auth/social/providers").methods(crow::HTTPMethod::GET)
    ([&]() {
        nlohmann::json providers = nlohmann::json::array();
        auto add = [&](const char* name, const char* env_key) {
            const char* v = std::getenv(env_key);
            if (v && std::string(v) == "1") providers.push_back(name);
        };
        add("google",    "SCHICHTID_GOOGLE_ENABLED");
        add("apple",     "SCHICHTID_APPLE_ENABLED");
        add("facebook",  "SCHICHTID_FACEBOOK_ENABLED");
        add("github",    "SCHICHTID_GITHUB_ENABLED");
        add("microsoft", "SCHICHTID_MICROSOFT_ENABLED");
        add("discord",   "SCHICHTID_DISCORD_ENABLED");
        add("linkedin",  "SCHICHTID_LINKEDIN_ENABLED");
        add("twitter",   "SCHICHTID_TWITTER_ENABLED");
        add("slack",     "SCHICHTID_SLACK_ENABLED");
        if (cfg.whatsapp_enabled) providers.push_back("whatsapp");
        return json_ok(cfg, wrap(1, "ok", {{"providers", providers}}));
    });

    // =============================================================
    // WhatsApp OTP via Meta Cloud API
    // POST /v1/auth/whatsapp/challenge
    // POST /v1/auth/whatsapp/verify
    // =============================================================
    CROW_ROUTE(app, "/v1/auth/whatsapp/challenge").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            auto in  = nlohmann::json::parse(req.body);
            auto out = auth.whatsapp_challenge(in, req.remote_ip_address);
            return json_ok(cfg, wrap(out.code, out.message, out.resource), 200);
        } catch (const std::exception& e) {
            return json_ok(cfg, wrap(0, std::string("bad request: ") + e.what(),
                           nlohmann::json::object()), 400);
        }
    });

    CROW_ROUTE(app, "/v1/auth/whatsapp/verify").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            auto in  = nlohmann::json::parse(req.body);
            auto out = auth.whatsapp_verify(in, req.remote_ip_address);
            crow::response res = json_ok(cfg, wrap(out.code, out.message, out.resource), 200);
            if (out.code == 1 && out.resource.contains("session_cookie")) {
                std::string cv = out.resource["session_cookie"].get<std::string>();
                nlohmann::json cleaned = out.resource;
                cleaned.erase("session_cookie");
                res.body = wrap(out.code, out.message, cleaned).dump();
                set_cookie(res, cfg, cv);
            }
            return res;
        } catch (const std::exception& e) {
            return json_ok(cfg, wrap(0, std::string("bad request: ") + e.what(),
                           nlohmann::json::object()), 400);
        }
    });
}

} // namespace schichtid
