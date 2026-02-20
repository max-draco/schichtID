#pragma once
// login_service.h
// Core business logic for the hosted login UI service.
// Orchestrates: OTP flows, social OAuth, CSRF state management.

#include <string>
#include <map>
#include <random>
#include <sstream>
#include <stdexcept>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include "../config.h"
#include "social_providers.h"
#include "../../../includes/libs/json.hpp"

namespace schichtid {

// ─────────────────────────────────────────────────────────────────────────────
// Tiny in-memory CSRF state store (per-process, resets on restart).
// For production scale, back with Redis or a DB table.
// ─────────────────────────────────────────────────────────────────────────────
struct StateEntry {
    std::string provider;
    std::string redirect_uri;
    std::string code_verifier;   // Twitter PKCE
    std::string nonce;
    long long   expires_at;
};

class CsrfStateStore {
public:
    std::string create(const std::string& provider,
                        const std::string& redirect_uri,
                        const std::string& code_verifier = "",
                        const std::string& nonce = "") {
        std::string state = random_hex(24);
        long long now = (long long)time(nullptr);
        std::lock_guard<std::mutex> lk(mu_);
        // Purge expired
        for (auto it = store_.begin(); it != store_.end(); ) {
            if (it->second.expires_at < now) it = store_.erase(it);
            else ++it;
        }
        store_[state] = {provider, redirect_uri, code_verifier, nonce, now + 600};
        return state;
    }

    bool consume(const std::string& state, StateEntry& out) {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = store_.find(state);
        if (it == store_.end()) return false;
        if (it->second.expires_at < (long long)time(nullptr)) {
            store_.erase(it);
            return false;
        }
        out = it->second;
        store_.erase(it);
        return true;
    }

private:
    std::mutex mu_;
    std::map<std::string, StateEntry> store_;

    static std::string random_hex(size_t bytes) {
        std::vector<unsigned char> buf(bytes);
        RAND_bytes(buf.data(), (int)bytes);
        std::ostringstream ss;
        for (auto b : buf) ss << std::hex << std::setw(2) << std::setfill('0') << (int)b;
        return ss.str();
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// LoginService — main orchestrator
// ─────────────────────────────────────────────────────────────────────────────
class LoginService {
public:
    explicit LoginService(const LoginConfig& cfg)
        : cfg_(cfg), state_store_() {}

    // ------------------------------------------------------------------
    // Build redirect URL to provider's login page
    // Returns: { "redirect_url": "https://accounts.google.com/..." }
    // ------------------------------------------------------------------
    struct StartSocialResult {
        std::string redirect_url;
        std::string error;
    };

    StartSocialResult start_social_login(const std::string& provider_name,
                                          const std::string& redirect_uri) {
        if (!is_provider_enabled(provider_name, cfg_))
            return {"", "Provider '" + provider_name + "' is not enabled"};
        if (provider_name == "whatsapp")
            return {"", "WhatsApp uses OTP flow, not OAuth redirect"};

        try {
            auto provider = make_provider(provider_name, cfg_);
            std::string callback_url = cfg_.public_base_url
                                     + "/login/social/" + provider_name + "/callback";

            std::string code_verifier, nonce;
            // Twitter requires PKCE
            if (provider_name == "twitter") {
                code_verifier = random_token(43);
            }
            // OIDC providers benefit from nonce
            if (provider_name == "google" || provider_name == "microsoft"
                || provider_name == "apple") {
                nonce = random_token(16);
            }

            std::string state = state_store_.create(provider_name, redirect_uri,
                                                     code_verifier, nonce);
            std::string url = provider->build_auth_url(state, callback_url, nonce, code_verifier);
            return {url, ""};
        } catch (const std::exception& e) {
            return {"", std::string("start_social_login: ") + e.what()};
        }
    }

    // ------------------------------------------------------------------
    // Handle provider callback (code + state from query params)
    // Returns a SocialProfile on success.
    // Caller (routes.h) then POSTs to auth_service /v1/auth/social/link.
    // ------------------------------------------------------------------
    struct CallbackResult {
        SocialProfile profile;
        std::string redirect_uri;
        std::string error;
        bool success{false};
    };

    CallbackResult handle_callback(const std::string& provider_name,
                                    const std::string& code,
                                    const std::string& state) {
        // Validate CSRF state
        StateEntry entry;
        if (!state_store_.consume(state, entry)) {
            return {{}, "", "Invalid or expired state parameter (CSRF check failed)", false};
        }
        if (entry.provider != provider_name) {
            return {{}, "", "State/provider mismatch", false};
        }

        try {
            auto provider = make_provider(provider_name, cfg_);
            std::string callback_url = cfg_.public_base_url
                                     + "/login/social/" + provider_name + "/callback";

            std::string access_token = provider->exchange_code(code, callback_url,
                                                                entry.code_verifier);
            SocialProfile profile    = provider->fetch_profile(access_token);
            profile.provider         = provider_name; // ensure set

            return {profile, entry.redirect_uri, "", true};
        } catch (const std::exception& e) {
            return {{}, entry.redirect_uri, std::string(e.what()), false};
        }
    }

    // ------------------------------------------------------------------
    // Call auth_service to link social profile and get session cookie
    // Returns: { "session_cookie": "...", "user_id": "...", ... }
    // ------------------------------------------------------------------
    struct LinkResult {
        std::string session_cookie;
        std::string access_token;
        std::string user_id;
        std::string error;
        bool success{false};
    };

    LinkResult link_social_to_auth(const SocialProfile& profile, const std::string& ip) {
        nlohmann::json payload = {
            {"provider",         profile.provider},
            {"provider_user_id", profile.provider_user_id},
            {"email",            profile.email},
            {"display_name",     profile.display_name},
            {"picture_url",      profile.picture_url},
            {"locale",           profile.locale},
            {"raw_profile",      profile.raw},
        };

        try {
            // Forward client IP
            std::vector<std::string> headers = {
                "Content-Type: application/json",
                "X-Forwarded-For: " + ip,
                "X-Internal-Service: login_service",
            };
            auto resp = http_post_json_str(
                cfg_.auth_base_url + "/v1/auth/social/link",
                payload.dump(), headers
            );
            auto j = nlohmann::json::parse(resp);
            if (!j.contains("response")) return {"","","","Malformed auth response",false};

            auto& r = j["response"];
            int code_val = r.value("code", 0);
            if (code_val != 1) {
                std::string msg = r.contains("payload") ? r["payload"].value("message","unknown error") : "auth failed";
                return {"","","",msg,false};
            }

            auto& res = r["payload"]["resource"];
            LinkResult lr;
            lr.session_cookie = res.value("session_cookie", "");
            lr.access_token   = res.value("access_token",   "");
            lr.user_id        = res.value("user_id",        "");
            lr.success        = !lr.user_id.empty();
            if (!lr.success) lr.error = "No user_id in response";
            return lr;
        } catch (const std::exception& e) {
            return {"","","",std::string("link_social_to_auth: ") + e.what(),false};
        }
    }

    const LoginConfig& config() const { return cfg_; }

private:
    LoginConfig        cfg_;
    CsrfStateStore     state_store_;

    static std::string random_token(size_t len) {
        static const char charset[] =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
        std::random_device rd;
        std::mt19937       rng(rd());
        std::uniform_int_distribution<size_t> dist(0, sizeof(charset) - 2);
        std::string out;
        out.reserve(len);
        for (size_t i = 0; i < len; i++) out += charset[dist(rng)];
        return out;
    }
};

} // namespace schichtid
