#pragma once
// routes.h — All HTTP routes for the SchichtID login_service.
// Serves the hosted login UI and handles social OAuth flows.

#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"
#include "config.h"
#include "pages.h"
#include "services/login_service.h"
#include "services/social_providers.h"

namespace schichtid {

// ─────────────────────────────────────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────────────────────────────────────

// Get query parameter from Crow request URL
static std::string qp(const crow::request& req, const std::string& key) {
    // Crow stores query_string separately
    auto& qs = req.url_params;
    auto* v = qs.get(key.c_str());
    return v ? std::string(v) : "";
}

static void add_cors(crow::response& res, const LoginConfig& cfg) {
    res.add_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    res.add_header("Access-Control-Allow-Headers", "Content-Type, Authorization, X-CSRF-Token");
    if (cfg.cors_credentials) res.add_header("Access-Control-Allow-Credentials", "true");
}

static crow::response html_response(const std::string& html_body, int status = 200) {
    crow::response res(status);
    res.set_header("Content-Type", "text/html; charset=utf-8");
    res.set_header("X-Content-Type-Options", "nosniff");
    res.set_header("X-Frame-Options", "SAMEORIGIN");
    res.set_header("Referrer-Policy", "strict-origin-when-cross-origin");
    res.write(html_body);
    return res;
}

static crow::response json_resp(const nlohmann::json& body, int status = 200) {
    crow::response res(status);
    res.set_header("Content-Type", "application/json");
    res.write(body.dump());
    return res;
}

static crow::response redirect_to(const std::string& url, int status = 302) {
    crow::response res(status);
    res.add_header("Location", url);
    return res;
}

// Read session cookie from request
static std::string get_cookie(const crow::request& req, const std::string& name) {
    const std::string cookie = req.get_header_value("Cookie");
    if (cookie.empty()) return "";
    std::string needle = name + "=";
    auto pos = cookie.find(needle);
    if (pos == std::string::npos) return "";
    pos += needle.size();
    auto end = cookie.find(';', pos);
    return cookie.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
}

// Set session cookie on response (mirrors auth_service cookie setting)
static void set_session_cookie(crow::response& res, const LoginConfig& cfg,
                                const std::string& value) {
    std::string c = cfg.cookie_name + "=" + value
        + "; Path=/; Domain=" + cfg.cookie_domain
        + "; Max-Age=" + std::to_string(cfg.session_ttl_seconds)
        + (cfg.cookie_http_only ? "; HttpOnly" : "")
        + (cfg.cookie_secure ? "; Secure" : "")
        + "; SameSite=" + cfg.cookie_same_site;
    res.add_header("Set-Cookie", c);
}

static void clear_session_cookie(crow::response& res, const LoginConfig& cfg) {
    res.add_header("Set-Cookie",
        cfg.cookie_name + "=; Path=/; Domain=" + cfg.cookie_domain
        + "; Max-Age=0; HttpOnly; Secure; SameSite=" + cfg.cookie_same_site);
}

// Proxy a request to auth_service and return the parsed JSON
static nlohmann::json proxy_auth_post(const std::string& auth_url,
                                       const std::string& json_body,
                                       const std::string& client_ip) {
    std::vector<std::string> hdrs = {
        "Content-Type: application/json",
        "X-Forwarded-For: " + client_ip,
    };
    std::string resp = http_post_json_str(auth_url, json_body, hdrs);
    return nlohmann::json::parse(resp);
}

// ─────────────────────────────────────────────────────────────────────────────
// Route registration
// ─────────────────────────────────────────────────────────────────────────────
inline void register_login_routes(crow::SimpleApp& app,
                                   LoginService& svc,
                                   const LoginConfig& cfg) {

    auto providers = enabled_providers(cfg);

    // ──────────────────────────────────────────────────────────────────────
    // Health
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/health").methods(crow::HTTPMethod::GET)
    ([&]() {
        return json_resp({{"ok", true}, {"service", "schichtid-login"}});
    });

    // ──────────────────────────────────────────────────────────────────────
    // GET /login — Hosted login page
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/login").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string redirect_uri = qp(req, "redirect_uri");
        std::string error        = qp(req, "error");
        if (redirect_uri.empty()) redirect_uri = cfg.default_redirect_uri;
        return html_response(pages::login_page(cfg, providers, redirect_uri, error));
    });

    // Root redirect → /login
    CROW_ROUTE(app, "/").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        return redirect_to("/login?" + std::string(req.raw_url.find('?') != std::string::npos
            ? req.raw_url.substr(req.raw_url.find('?') + 1) : ""));
    });

    // ──────────────────────────────────────────────────────────────────────
    // POST /login/start — proxy OTP challenge to auth_service
    // body: { "identifier": "email@x.com" }
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/login/start").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            auto in  = nlohmann::json::parse(req.body);
            auto out = proxy_auth_post(cfg.auth_base_url + "/v1/auth/challenge",
                                        in.dump(), req.remote_ip_address);
            return json_resp(out);
        } catch (const std::exception& e) {
            return json_resp({{"error", e.what()}}, 400);
        }
    });

    // ──────────────────────────────────────────────────────────────────────
    // POST /login/verify — proxy OTP verify to auth_service, set cookie
    // body: { "challenge_id": "...", "otp": "123456" }
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/login/verify").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        try {
            auto in  = nlohmann::json::parse(req.body);
            auto out = proxy_auth_post(cfg.auth_base_url + "/v1/auth/verify",
                                        in.dump(), req.remote_ip_address);
            crow::response res = json_resp(out);
            // Auth service returns session_cookie in JSON — extract and set as cookie header
            if (out.contains("response") &&
                out["response"].contains("payload") &&
                out["response"]["payload"].contains("resource") &&
                out["response"]["payload"]["resource"].contains("session_cookie")) {
                std::string cv = out["response"]["payload"]["resource"]["session_cookie"].get<std::string>();
                set_session_cookie(res, cfg, cv);
                // Strip from JSON body
                out["response"]["payload"]["resource"].erase("session_cookie");
                res.body = out.dump();
            }
            return res;
        } catch (const std::exception& e) {
            return json_resp({{"error", e.what()}}, 400);
        }
    });

    // ──────────────────────────────────────────────────────────────────────
    // POST /login/whatsapp/start — WhatsApp OTP challenge
    // body: { "phone": "+1234567890" }
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/login/whatsapp/start").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        if (!cfg.whatsapp_enabled)
            return json_resp({{"error","WhatsApp OTP not enabled"}}, 403);
        try {
            auto in  = nlohmann::json::parse(req.body);
            auto out = proxy_auth_post(cfg.auth_base_url + "/v1/auth/whatsapp/challenge",
                                        in.dump(), req.remote_ip_address);
            return json_resp(out);
        } catch (const std::exception& e) {
            return json_resp({{"error", e.what()}}, 400);
        }
    });

    // ──────────────────────────────────────────────────────────────────────
    // POST /login/whatsapp/verify — WhatsApp OTP verify, set cookie
    // body: { "challenge_id": "...", "otp": "123456" }
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/login/whatsapp/verify").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        if (!cfg.whatsapp_enabled)
            return json_resp({{"error","WhatsApp OTP not enabled"}}, 403);
        try {
            auto in  = nlohmann::json::parse(req.body);
            auto out = proxy_auth_post(cfg.auth_base_url + "/v1/auth/whatsapp/verify",
                                        in.dump(), req.remote_ip_address);
            crow::response res = json_resp(out);
            if (out.contains("response") &&
                out["response"]["payload"]["resource"].contains("session_cookie")) {
                std::string cv = out["response"]["payload"]["resource"]["session_cookie"].get<std::string>();
                set_session_cookie(res, cfg, cv);
                out["response"]["payload"]["resource"].erase("session_cookie");
                res.body = out.dump();
            }
            return res;
        } catch (const std::exception& e) {
            return json_resp({{"error", e.what()}}, 400);
        }
    });

    // ──────────────────────────────────────────────────────────────────────
    // GET /login/social — JSON list of enabled providers
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/login/social").methods(crow::HTTPMethod::GET)
    ([&]() {
        nlohmann::json arr = nlohmann::json::array();
        for (auto& p : providers) arr.push_back(p);
        return json_resp({{"providers", arr}});
    });

    // ──────────────────────────────────────────────────────────────────────
    // GET /login/social/{provider} — Redirect to provider's auth page
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/login/social/<string>").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req, const std::string& provider_name) {
        std::string redirect_uri = qp(req, "redirect_uri");
        if (redirect_uri.empty()) redirect_uri = cfg.default_redirect_uri;

        auto result = svc.start_social_login(provider_name, redirect_uri);
        if (!result.error.empty()) {
            return html_response(pages::error_page(cfg, "Cannot start " + provider_name + " login", result.error), 400);
        }
        return redirect_to(result.redirect_url);
    });

    // ──────────────────────────────────────────────────────────────────────
    // GET /login/social/{provider}/callback — Handle OAuth callback
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/login/social/<string>/callback").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req, const std::string& provider_name) {
        std::string code  = qp(req, "code");
        std::string state = qp(req, "state");
        std::string err   = qp(req, "error");

        if (!err.empty()) {
            return html_response(pages::error_page(cfg,
                "Login denied by " + provider_name,
                qp(req, "error_description")), 400);
        }
        if (code.empty() || state.empty()) {
            return html_response(pages::error_page(cfg, "Invalid callback", "Missing code or state"), 400);
        }

        // Apple sends form POST but we handle it as GET with query params from redirect
        auto cbr = svc.handle_callback(provider_name, code, state);
        if (!cbr.success) {
            return html_response(pages::error_page(cfg,
                "Authentication failed", cbr.error), 400);
        }

        // Link to auth service → get session cookie
        auto lr = svc.link_social_to_auth(cbr.profile, req.remote_ip_address);
        if (!lr.success) {
            return html_response(pages::error_page(cfg,
                "Account linking failed", lr.error), 400);
        }

        // Set cookie and redirect to final destination
        crow::response res = redirect_to(cbr.redirect_uri.empty() ? cfg.default_redirect_uri : cbr.redirect_uri);
        set_session_cookie(res, cfg, lr.session_cookie);
        return res;
    });

    // Apple also sends POST on callback (form_post response_mode)
    CROW_ROUTE(app, "/login/social/apple/callback").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        // Parse form body: code=...&state=...&user=...
        auto body = req.body;
        auto get_form_val = [&](const std::string& key) -> std::string {
            std::string needle = key + "=";
            auto pos = body.find(needle);
            if (pos == std::string::npos) return "";
            pos += needle.size();
            auto end = body.find('&', pos);
            // URL-decode
            std::string raw = body.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
            CURL* curl = curl_easy_init();
            if (!curl) return raw;
            int out_len;
            char* dec = curl_easy_unescape(curl, raw.c_str(), (int)raw.size(), &out_len);
            std::string result = dec ? std::string(dec, out_len) : raw;
            if (dec) curl_free(dec);
            curl_easy_cleanup(curl);
            return result;
        };
        std::string code  = get_form_val("code");
        std::string state = get_form_val("state");

        if (code.empty() || state.empty())
            return html_response(pages::error_page(cfg, "Invalid Apple callback", "Missing code or state"), 400);

        auto cbr = svc.handle_callback("apple", code, state);
        if (!cbr.success)
            return html_response(pages::error_page(cfg, "Apple Sign In failed", cbr.error), 400);

        auto lr = svc.link_social_to_auth(cbr.profile, req.remote_ip_address);
        if (!lr.success)
            return html_response(pages::error_page(cfg, "Account linking failed", lr.error), 400);

        crow::response res = redirect_to(cbr.redirect_uri.empty() ? cfg.default_redirect_uri : cbr.redirect_uri);
        set_session_cookie(res, cfg, lr.session_cookie);
        return res;
    });

    // ──────────────────────────────────────────────────────────────────────
    // GET /consent — OAuth consent page (called by oauth_service redirect)
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/consent").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string client_name = qp(req, "client_name");
        std::string client_id   = qp(req, "client_id");
        std::string scopes_str  = qp(req, "scopes");
        std::string redirect    = qp(req, "redirect_uri");
        std::string state       = qp(req, "state");
        std::string error       = qp(req, "error");

        // Check user is authenticated
        std::string cookie = get_cookie(req, cfg.cookie_name);
        if (cookie.empty()) {
            return redirect_to("/login?redirect_uri=" + url_encode("/consent?" + req.raw_url.substr(
                req.raw_url.find('?') != std::string::npos ? req.raw_url.find('?') + 1 : 0)));
        }

        // Parse scopes
        std::vector<std::string> scopes;
        std::istringstream ss(scopes_str);
        std::string s;
        while (std::getline(ss, s, ' ')) if (!s.empty()) scopes.push_back(s);

        if (client_name.empty()) client_name = client_id;
        return html_response(pages::consent_page(cfg, client_name, client_id,
                                                   scopes, redirect, state, error));
    });

    // ──────────────────────────────────────────────────────────────────────
    // POST /consent/approve — User approves, redirect to oauth_service
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/consent/approve").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        // Crow parses form body via url_params on POST
        // We parse body manually as it comes as form-urlencoded
        auto get_fp = [&](const std::string& key) -> std::string {
            auto body = req.body;
            std::string needle = key + "=";
            auto pos = body.find(needle);
            if (pos == std::string::npos) return "";
            pos += needle.size();
            auto end = body.find('&', pos);
            return body.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        };
        std::string client_id   = get_fp("client_id");
        std::string redirect    = get_fp("redirect_uri");
        std::string state       = get_fp("state");
        std::string cookie      = get_cookie(req, cfg.cookie_name);

        // Proxy approve to oauth_service /v1/oauth/consent/approve
        try {
            nlohmann::json payload = {
                {"client_id",    client_id},
                {"redirect_uri", redirect},
                {"state",        state},
                {"session_cookie", cookie},
                {"approved", true},
            };
            auto resp = proxy_auth_post(cfg.oauth_base_url + "/v1/oauth/consent/approve",
                                         payload.dump(), req.remote_ip_address);
            if (resp.contains("redirect_to")) {
                return redirect_to(resp["redirect_to"].get<std::string>());
            }
            return html_response(pages::error_page(cfg, "Consent approval failed",
                resp.value("error", "Unknown error")), 400);
        } catch (const std::exception& e) {
            return html_response(pages::error_page(cfg, "Internal error", e.what()), 500);
        }
    });

    // ──────────────────────────────────────────────────────────────────────
    // POST /consent/deny — User denies
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/consent/deny").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& req) {
        auto get_fp = [&](const std::string& key) -> std::string {
            auto body = req.body;
            std::string needle = key + "=";
            auto pos = body.find(needle);
            if (pos == std::string::npos) return "";
            pos += needle.size();
            auto end = body.find('&', pos);
            return body.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        };
        std::string redirect = get_fp("redirect_uri");
        std::string state    = get_fp("state");
        // Redirect back with error=access_denied
        std::string denied_url = redirect + "?error=access_denied&error_description=User+denied+access";
        if (!state.empty()) denied_url += "&state=" + state;
        return redirect_to(denied_url);
    });

    // ──────────────────────────────────────────────────────────────────────
    // GET /logged-out — Post-logout page
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/logged-out").methods(crow::HTTPMethod::GET)
    ([&]() {
        return html_response(pages::logged_out_page(cfg));
    });

    // ──────────────────────────────────────────────────────────────────────
    // GET /error — Error page
    // ──────────────────────────────────────────────────────────────────────
    CROW_ROUTE(app, "/error").methods(crow::HTTPMethod::GET)
    ([&](const crow::request& req) {
        std::string msg    = qp(req, "message");
        std::string detail = qp(req, "detail");
        if (msg.empty()) msg = "An error occurred";
        return html_response(pages::error_page(cfg, msg, detail), 400);
    });

    // OPTIONS for CORS preflight
    app.route_dynamic("/<path>")
        .methods(crow::HTTPMethod::OPTIONS)
        ([&](const crow::request&, std::string) {
            crow::response res(204);
            add_cors(res, cfg);
            return res;
        });
}

} // namespace schichtid
