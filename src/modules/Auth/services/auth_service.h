#pragma once
#include <ctime>
#include <string>
#include <algorithm>

#include <pqxx/pqxx>
#include "../../../includes/libs/json.hpp"
#include <jwt-cpp/jwt.h>

#include "../config.h"
#include "../../../includes/wsDbConfig/wsDbConfig.h"
#include "../util/crypto.h"        // sha256_hex(), random_token(), random_numeric_code()
#include "../util/http_client.h"   // http_post_json()

namespace schichtid {

struct ApiOut {
    int code{0};
    std::string message;
    nlohmann::json resource = nlohmann::json::object();
};

class AuthService {
public:
    AuthService(wsDbConfig& db, const AuthConfig& cfg) : db_(db), cfg_(cfg) {}

    // =========================
    // POST /v1/auth/challenge
    // body: { "identifier": "email@x.com" OR "+2547..." }
    // =========================
    ApiOut challenge(const nlohmann::json& in, const std::string& ip) {
        // validate
        if (!in.contains("identifier") || !in["identifier"].is_string()) {
            return {0, "identifier required"};
        }

        std::string identifier = in["identifier"].get<std::string>();
        trim_inplace(identifier);
        if (identifier.empty()) return {0, "identifier empty"};

        const bool is_email = (identifier.find('@') != std::string::npos);

        // generate OTP + challenge
        const std::string otp = random_numeric_code(6);
        const std::string otp_hash = sha256_hex(otp);
        const std::string challenge_id = random_token(40);

        const std::time_t now = std::time(nullptr);
        const std::time_t exp = now + cfg_.challenge_ttl_seconds;

        try {
            pqxx::work w(db_.conn());

            // Rate limiting: max 5 challenges per identifier per 10 minutes
            {
                auto rl = w.exec_params(
                    "SELECT count(*) FROM auth_challenges "
                    "WHERE identifier=$1 AND created_at > now() - interval '10 minutes'",
                    identifier
                );
                if (!rl.empty() && rl[0][0].as<int>() >= 5) {
                    return {0, "rate limited: too many challenges, try again later"};
                }
            }

            // Rate limiting: max 10 challenges per IP per 10 minutes
            {
                auto rl = w.exec_params(
                    "SELECT count(*) FROM auth_challenges "
                    "WHERE ip=$1::inet AND created_at > now() - interval '10 minutes'",
                    ip
                );
                if (!rl.empty() && rl[0][0].as<int>() >= 10) {
                    return {0, "rate limited: too many requests from this IP"};
                }
            }

            // Log to rate_limits table
            w.exec_params(
                "INSERT INTO rate_limits (key, window_start) "
                "VALUES ($1, date_trunc('minute', now())) "
                "ON CONFLICT (key, window_start) DO UPDATE SET hit_count = rate_limits.hit_count + 1",
                "challenge:ident:" + identifier
            );

            w.exec_params(
                "INSERT INTO auth_challenges (challenge_id, identifier, otp_hash, exp, attempts, ip, created_at) "
                "VALUES ($1,$2,$3,to_timestamp($4),0,$5,now())",
                challenge_id, identifier, otp_hash, (long long)exp, ip
            );

            w.commit();

            // Fire-and-forget send OTP through Mail microservice
            // Mail endpoint contract: POST /v1/mail/otp
            nlohmann::json payload = {
                {"identifier", identifier},
                {"type", is_email ? "email" : "whatsapp"},
                {"code", otp},
                {"ttl_seconds", cfg_.challenge_ttl_seconds}
            };

            http_post_json(cfg_.mail_base_url + "/v1/mail/otp", payload.dump(),
                           {"Content-Type: application/json"});

            ApiOut out;
            out.code = 1;
            out.message = "challenge issued";
            out.resource = {
                {"challenge_id", challenge_id},
                {"expires_in", cfg_.challenge_ttl_seconds},
                {"method", is_email ? "email" : "whatsapp"}
            };
            return out;

        } catch (const std::exception& e) {
            return {0, std::string("challenge failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/auth/verify
    // body: { "challenge_id": "...", "otp": "123456" }
    // =========================
    ApiOut verify(const nlohmann::json& in, const std::string& ip) {
        if (!in.contains("challenge_id") || !in["challenge_id"].is_string()) {
            return {0, "challenge_id required"};
        }
        if (!in.contains("otp") || !in["otp"].is_string()) {
            return {0, "otp required"};
        }

        std::string challenge_id = in["challenge_id"].get<std::string>();
        std::string otp = in["otp"].get<std::string>();
        trim_inplace(challenge_id);
        trim_inplace(otp);

        if (challenge_id.empty() || otp.empty()) return {0, "invalid input"};

        const std::string otp_hash = sha256_hex(otp);

        try {
            pqxx::work w(db_.conn());

            // Load challenge
            auto r = w.exec_params(
                "SELECT identifier, otp_hash, extract(epoch from exp)::bigint, attempts "
                "FROM auth_challenges WHERE challenge_id=$1",
                challenge_id
            );

            if (r.empty()) return {0, "challenge not found"};

            const std::string identifier = r[0][0].c_str();
            const std::string stored_hash = r[0][1].c_str();
            const long long exp_epoch = r[0][2].as<long long>();
            const int attempts = r[0][3].as<int>();

            const long long now = (long long)std::time(nullptr);

            if (now > exp_epoch) {
                // cleanup expired challenge
                w.exec_params("DELETE FROM auth_challenges WHERE challenge_id=$1", challenge_id);
                w.commit();
                return {0, "challenge expired"};
            }

            if (attempts >= cfg_.max_otp_attempts) {
                w.exec_params("DELETE FROM auth_challenges WHERE challenge_id=$1", challenge_id);
                w.commit();
                return {0, "too many attempts"};
            }

            if (stored_hash != otp_hash) {
                w.exec_params("UPDATE auth_challenges SET attempts = attempts + 1 WHERE challenge_id=$1", challenge_id);
                w.commit();

                int left = std::max(0, cfg_.max_otp_attempts - (attempts + 1));
                ApiOut out;
                out.code = 0;
                out.message = "invalid otp";
                out.resource = {{"attempts_left", left}};
                return out;
            }

            // OTP valid -> find or create user
            const bool is_email = (identifier.find('@') != std::string::npos);

            pqxx::result u = w.exec_params(
                is_email
                    ? "SELECT id FROM users WHERE email=$1"
                    : "SELECT id FROM users WHERE whatsappnumber=$1",
                identifier
            );

            std::string user_id;
            if (u.empty()) {
                if (!cfg_.auto_register) {
                    return {0, "user not found"};
                }

                pqxx::result ins = w.exec_params(
                    is_email
                        ? "INSERT INTO users (email, created_at) VALUES ($1, now()) RETURNING id"
                        : "INSERT INTO users (whatsappnumber, created_at) VALUES ($1, now()) RETURNING id",
                    identifier
                );
                user_id = ins[0][0].c_str();
            } else {
                user_id = u[0][0].c_str();
            }

            // Create session
            const std::string session_cookie = random_token(48);
            const std::string session_hash = sha256_hex(session_cookie);
            const long long sess_exp = now + cfg_.session_ttl_seconds;

            w.exec_params(
                "INSERT INTO user_sessions (user_id, session_hash, exp, revoked_at, ip, created_at) "
                "VALUES ($1,$2,to_timestamp($3),NULL,$4,now())",
                user_id, session_hash, sess_exp, ip
            );

            // Consume challenge (single use)
            w.exec_params("DELETE FROM auth_challenges WHERE challenge_id=$1", challenge_id);

            // Issue JWT access token (HS256 for now)
            // NOTE: later: switch to EdDSA and fetch signing key from Keys service.
            auto token = jwt::create()
                .set_issuer(cfg_.jwt_issuer)
                .set_subject(user_id)
                .set_payload_claim("uid", jwt::claim(user_id))
                .set_issued_at(std::chrono::system_clock::now())
                .set_expires_at(std::chrono::system_clock::now() + std::chrono::seconds(cfg_.access_token_ttl))
                .sign(jwt::algorithm::hs256{cfg_.jwt_secret});

            w.commit();

            ApiOut out;
            out.code = 1;
            out.message = "verified";
            out.resource = {
                {"access_token", token},
                {"token_type", "Bearer"},
                {"expires_in", cfg_.access_token_ttl},
                {"user_id", user_id},
                {"session_cookie", session_cookie} // routes.h will convert to Set-Cookie header
            };
            return out;

        } catch (const std::exception& e) {
            return {0, std::string("verify failed: ") + e.what()};
        }
    }

    // unchanged
    ApiOut session(const std::string& cookie_value) {
        if (cookie_value.empty()) return {0, "no session"};

        const std::string session_hash = sha256_hex(cookie_value);
        pqxx::work w(db_.conn());

        auto r = w.exec_params(
            "SELECT user_id, extract(epoch from exp)::bigint, revoked_at IS NOT NULL "
            "FROM user_sessions WHERE session_hash=$1",
            session_hash
        );
        if (r.empty()) return {0, "invalid session"};

        const std::string user_id = r[0][0].c_str();
        const long long exp_epoch = r[0][1].as<long long>();
        const bool revoked = r[0][2].as<bool>();

        const long long now = static_cast<long long>(std::time(nullptr));
        if (revoked) return {0, "revoked"};
        if (now > exp_epoch) return {0, "expired"};

        auto u = w.exec_params("SELECT email, whatsappnumber FROM users WHERE id=$1", user_id);

        nlohmann::json user = nlohmann::json::object();
        user["id"] = user_id;

        if (!u.empty()) {
            user["email"] = u[0][0].is_null() ? "" : std::string(u[0][0].c_str());
            user["whatsappnumber"] = u[0][1].is_null() ? "" : std::string(u[0][1].c_str());
        }

        w.commit();

        ApiOut out;
        out.code = 1;
        out.message = "ok";
        out.resource = {{"user", user}};
        return out;
    }

    ApiOut logout(const std::string& cookie_value) {
        if (cookie_value.empty()) return {1, "already logged out"};

        const std::string session_hash = sha256_hex(cookie_value);
        pqxx::work w(db_.conn());
        w.exec_params("UPDATE user_sessions SET revoked_at=now() WHERE session_hash=$1", session_hash);
        w.commit();
        return {1, "logged out"};
    }

    // =========================
    // POST /v1/auth/social/link
    // Called by login_service after completing a social OAuth flow.
    // body: {
    //   "provider":         "google" | "apple" | "facebook" | "github" | "microsoft" | ...
    //   "provider_user_id": "<provider's user ID string>",
    //   "email":            "user@example.com",        (optional but recommended)
    //   "display_name":     "Jane Doe",                (optional)
    //   "picture_url":      "https://...",             (optional)
    //   "locale":           "en",                      (optional)
    //   "raw_profile":      { ... }                    (optional — full provider JSON)
    // }
    // =========================
    ApiOut social_link(const nlohmann::json& in, const std::string& ip) {
        if (!in.contains("provider") || !in["provider"].is_string())
            return {0, "provider required"};
        if (!in.contains("provider_user_id") || !in["provider_user_id"].is_string())
            return {0, "provider_user_id required"};

        std::string provider         = in["provider"].get<std::string>();
        std::string provider_user_id = in["provider_user_id"].get<std::string>();
        std::string email            = in.value("email", "");
        std::string display_name     = in.value("display_name", "");
        std::string picture_url      = in.value("picture_url", "");
        std::string locale           = in.value("locale", "en");
        std::string raw_profile      = in.contains("raw_profile") ? in["raw_profile"].dump() : "{}";

        trim_inplace(provider);
        trim_inplace(provider_user_id);
        trim_inplace(email);
        if (provider.empty() || provider_user_id.empty())
            return {0, "provider and provider_user_id must be non-empty"};

        try {
            pqxx::work w(db_.conn());

            // 1. Check if this social account already exists → get linked user_id
            std::string user_id;
            auto existing = w.exec_params(
                "SELECT user_id FROM external_accounts "
                "WHERE provider=$1 AND provider_user_id=$2",
                provider, provider_user_id
            );

            if (!existing.empty()) {
                // Already linked — use existing user
                user_id = existing[0][0].c_str();
            } else {
                // Not linked yet → try to find user by email
                if (!email.empty()) {
                    auto by_email = w.exec_params(
                        "SELECT id FROM users WHERE lower(email)=lower($1)", email
                    );
                    if (!by_email.empty()) {
                        user_id = by_email[0][0].c_str();
                    }
                }

                // If no existing user → auto-register
                if (user_id.empty()) {
                    if (!cfg_.auto_register) {
                        return {0, "user not found and auto-register is disabled"};
                    }
                    // Create user
                    std::string ins_sql = email.empty()
                        ? "INSERT INTO users (display_name, avatar_url, locale, primary_provider, status) "
                          "VALUES ($1,$2,$3,$4,'active') RETURNING id"
                        : "INSERT INTO users (email, display_name, avatar_url, locale, primary_provider, status, email_verified) "
                          "VALUES (lower($5),$1,$2,$3,$4,'active',true) RETURNING id";

                    pqxx::result ins;
                    if (email.empty()) {
                        ins = w.exec_params(ins_sql,
                            display_name.empty() ? nullptr : pqxx::to_string(display_name),
                            picture_url.empty()  ? nullptr : pqxx::to_string(picture_url),
                            locale, provider
                        );
                    } else {
                        ins = w.exec_params(ins_sql,
                            display_name.empty() ? nullptr : pqxx::to_string(display_name),
                            picture_url.empty()  ? nullptr : pqxx::to_string(picture_url),
                            locale, provider, email
                        );
                    }
                    user_id = ins[0][0].c_str();
                }

                // Link external account
                w.exec_params(
                    "INSERT INTO external_accounts "
                    "(user_id, provider, provider_user_id, email, display_name, picture_url, locale, raw_profile, linked_at, last_used_at) "
                    "VALUES ($1,$2,$3,$4,$5,$6,$7,$8::jsonb,now(),now()) "
                    "ON CONFLICT (provider, provider_user_id) DO UPDATE SET "
                    "  email=EXCLUDED.email, display_name=EXCLUDED.display_name, "
                    "  picture_url=EXCLUDED.picture_url, raw_profile=EXCLUDED.raw_profile::jsonb, "
                    "  last_used_at=now()",
                    user_id, provider, provider_user_id,
                    email.empty()       ? nullptr : pqxx::to_string(email),
                    display_name.empty() ? nullptr : pqxx::to_string(display_name),
                    picture_url.empty() ? nullptr : pqxx::to_string(picture_url),
                    locale, raw_profile
                );
            }

            // Update last_used_at on subsequent logins
            if (!existing.empty()) {
                w.exec_params(
                    "UPDATE external_accounts SET last_used_at=now() "
                    "WHERE provider=$1 AND provider_user_id=$2",
                    provider, provider_user_id
                );
            }

            // 2. Check user is active
            auto user_row = w.exec_params(
                "SELECT status, display_name, email, avatar_url FROM users WHERE id=$1", user_id
            );
            if (user_row.empty()) return {0, "user not found after creation"};
            std::string status = user_row[0][0].c_str();
            if (status != "active") return {0, "account " + status};

            // 3. Issue session
            const std::string session_cookie = random_token(48);
            const std::string session_hash   = sha256_hex(session_cookie);
            const long long now_ts  = (long long)std::time(nullptr);
            const long long sess_exp = now_ts + cfg_.session_ttl_seconds;

            w.exec_params(
                "INSERT INTO user_sessions (user_id, session_hash, exp, ip, created_at) "
                "VALUES ($1,$2,to_timestamp($3),$4,now())",
                user_id, session_hash, sess_exp, ip
            );

            // 4. Issue JWT access token
            auto token = jwt::create()
                .set_issuer(cfg_.jwt_issuer)
                .set_subject(user_id)
                .set_payload_claim("uid",      jwt::claim(user_id))
                .set_payload_claim("provider", jwt::claim(provider))
                .set_issued_at(std::chrono::system_clock::now())
                .set_expires_at(std::chrono::system_clock::now() +
                                std::chrono::seconds(cfg_.access_token_ttl))
                .sign(jwt::algorithm::hs256{cfg_.jwt_secret});

            // 5. Audit log
            w.exec_params(
                "INSERT INTO social_login_events "
                "(user_id, provider, provider_user_id, event_type, ip) "
                "VALUES ($1,$2,$3,'login',$4)",
                user_id, provider, provider_user_id, ip
            );

            w.commit();

            ApiOut out;
            out.code = 1;
            out.message = "social login successful";
            out.resource = {
                {"access_token",   token},
                {"token_type",     "Bearer"},
                {"expires_in",     cfg_.access_token_ttl},
                {"user_id",        user_id},
                {"provider",       provider},
                {"session_cookie", session_cookie}
            };
            if (!user_row[0][1].is_null()) out.resource["display_name"] = user_row[0][1].c_str();
            if (!user_row[0][2].is_null()) out.resource["email"]        = user_row[0][2].c_str();
            if (!user_row[0][3].is_null()) out.resource["avatar_url"]   = user_row[0][3].c_str();
            return out;

        } catch (const std::exception& e) {
            return {0, std::string("social_link failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/auth/whatsapp/challenge
    // Send OTP via WhatsApp using Meta Cloud API.
    // body: { "phone": "+1234567890" }
    // =========================
    ApiOut whatsapp_challenge(const nlohmann::json& in, const std::string& ip) {
        if (!cfg_.whatsapp_enabled)
            return {0, "WhatsApp OTP is not enabled"};
        if (!in.contains("phone") || !in["phone"].is_string())
            return {0, "phone required"};

        std::string phone = in["phone"].get<std::string>();
        trim_inplace(phone);
        if (phone.empty()) return {0, "phone empty"};

        // Basic E.164 sanity check
        if (phone[0] != '+' || phone.size() < 8)
            return {0, "phone must be in E.164 format, e.g. +1234567890"};

        const std::string otp          = random_numeric_code(6);
        const std::string otp_hash     = sha256_hex(otp);
        const std::string challenge_id = random_token(40);
        const std::time_t now          = std::time(nullptr);
        const std::time_t exp          = now + cfg_.challenge_ttl_seconds;

        try {
            pqxx::work w(db_.conn());

            // Rate limit: 3 OTPs per phone per 10 minutes
            auto rl = w.exec_params(
                "SELECT count(*) FROM whatsapp_otp_sessions "
                "WHERE phone_number=$1 AND created_at > now() - interval '10 minutes'",
                phone
            );
            if (!rl.empty() && rl[0][0].as<int>() >= 3)
                return {0, "rate limited: too many WhatsApp OTPs, try again later"};

            // Store OTP session
            w.exec_params(
                "INSERT INTO whatsapp_otp_sessions "
                "(session_id, phone_number, otp_hash, ip, expires_at, created_at) "
                "VALUES ($1,$2,$3,$4,to_timestamp($5),now())",
                challenge_id, phone, otp_hash, ip, (long long)exp
            );
            w.commit();

            // Send OTP via Meta WhatsApp Cloud API
            // POST https://graph.facebook.com/v19.0/{phone_number_id}/messages
            nlohmann::json meta_payload = {
                {"messaging_product", "whatsapp"},
                {"to", phone},
                {"type", "template"},
                {"template", {
                    {"name", cfg_.meta_whatsapp_otp_template},
                    {"language", {{"code", "en"}}},
                    {"components", nlohmann::json::array({
                        {
                            {"type", "body"},
                            {"parameters", nlohmann::json::array({
                                {{"type", "text"}, {"text", otp}}
                            })}
                        },
                        {
                            {"type", "button"},
                            {"sub_type", "url"},
                            {"index", "0"},
                            {"parameters", nlohmann::json::array({
                                {{"type", "text"}, {"text", otp}}
                            })}
                        }
                    })}
                }}
            };

            std::string meta_url = "https://graph.facebook.com/"
                + cfg_.meta_whatsapp_api_version + "/"
                + cfg_.meta_whatsapp_phone_id + "/messages";

            http_post_json(meta_url, meta_payload.dump(), {
                "Content-Type: application/json",
                "Authorization: Bearer " + cfg_.meta_whatsapp_token
            });

            ApiOut out;
            out.code = 1;
            out.message = "WhatsApp OTP sent";
            out.resource = {
                {"challenge_id", challenge_id},
                {"expires_in",   cfg_.challenge_ttl_seconds},
                {"method",       "whatsapp_meta"},
                {"phone",        phone.substr(0, 4) + "****" + phone.substr(phone.size() - 2)}
            };
            return out;

        } catch (const std::exception& e) {
            return {0, std::string("whatsapp_challenge failed: ") + e.what()};
        }
    }

    // =========================
    // POST /v1/auth/whatsapp/verify
    // body: { "challenge_id": "...", "otp": "123456" }
    // =========================
    ApiOut whatsapp_verify(const nlohmann::json& in, const std::string& ip) {
        if (!in.contains("challenge_id") || !in["challenge_id"].is_string())
            return {0, "challenge_id required"};
        if (!in.contains("otp") || !in["otp"].is_string())
            return {0, "otp required"};

        std::string challenge_id = in["challenge_id"].get<std::string>();
        std::string otp          = in["otp"].get<std::string>();
        trim_inplace(challenge_id);
        trim_inplace(otp);

        const std::string otp_hash = sha256_hex(otp);

        try {
            pqxx::work w(db_.conn());

            auto r = w.exec_params(
                "SELECT phone_number, otp_hash, "
                "  extract(epoch from expires_at)::bigint, attempts, consumed_at "
                "FROM whatsapp_otp_sessions WHERE session_id=$1",
                challenge_id
            );
            if (r.empty()) return {0, "challenge not found"};

            const std::string phone      = r[0][0].c_str();
            const std::string stored_hash = r[0][1].c_str();
            const long long exp_epoch    = r[0][2].as<long long>();
            const int attempts           = r[0][3].as<int>();
            const bool consumed          = !r[0][4].is_null();

            if (consumed) return {0, "challenge already used"};

            const long long now = (long long)std::time(nullptr);
            if (now > exp_epoch) {
                w.exec_params("UPDATE whatsapp_otp_sessions SET consumed_at=now() WHERE session_id=$1", challenge_id);
                w.commit();
                return {0, "challenge expired"};
            }
            if (attempts >= cfg_.max_otp_attempts) {
                w.exec_params("UPDATE whatsapp_otp_sessions SET consumed_at=now() WHERE session_id=$1", challenge_id);
                w.commit();
                return {0, "too many attempts"};
            }
            if (stored_hash != otp_hash) {
                w.exec_params("UPDATE whatsapp_otp_sessions SET attempts=attempts+1 WHERE session_id=$1", challenge_id);
                w.commit();
                return {0, "invalid otp", {{"attempts_left", std::max(0, cfg_.max_otp_attempts - attempts - 1)}}};
            }

            // Mark consumed
            w.exec_params("UPDATE whatsapp_otp_sessions SET consumed_at=now() WHERE session_id=$1", challenge_id);

            // Find or create user by phone number
            auto u = w.exec_params(
                "SELECT id FROM users WHERE whatsappnumber=$1 OR phone_number=$1", phone
            );
            std::string user_id;
            if (u.empty()) {
                if (!cfg_.auto_register) return {0, "user not found"};
                auto ins = w.exec_params(
                    "INSERT INTO users (phone_number, phone_verified, primary_provider, status) "
                    "VALUES ($1,true,'whatsapp','active') RETURNING id",
                    phone
                );
                user_id = ins[0][0].c_str();
            } else {
                user_id = u[0][0].c_str();
            }

            // Issue session
            const std::string session_cookie = random_token(48);
            const std::string session_hash   = sha256_hex(session_cookie);
            const long long sess_exp = now + cfg_.session_ttl_seconds;
            w.exec_params(
                "INSERT INTO user_sessions (user_id, session_hash, exp, ip, created_at) "
                "VALUES ($1,$2,to_timestamp($3),$4,now())",
                user_id, session_hash, sess_exp, ip
            );

            // Issue JWT
            auto token = jwt::create()
                .set_issuer(cfg_.jwt_issuer)
                .set_subject(user_id)
                .set_payload_claim("uid",      jwt::claim(user_id))
                .set_payload_claim("provider", jwt::claim(std::string("whatsapp")))
                .set_issued_at(std::chrono::system_clock::now())
                .set_expires_at(std::chrono::system_clock::now() +
                                std::chrono::seconds(cfg_.access_token_ttl))
                .sign(jwt::algorithm::hs256{cfg_.jwt_secret});

            w.commit();

            ApiOut out;
            out.code = 1;
            out.message = "WhatsApp verified";
            out.resource = {
                {"access_token",   token},
                {"token_type",     "Bearer"},
                {"expires_in",     cfg_.access_token_ttl},
                {"user_id",        user_id},
                {"session_cookie", session_cookie}
            };
            return out;

        } catch (const std::exception& e) {
            return {0, std::string("whatsapp_verify failed: ") + e.what()};
        }
    }

private:
    wsDbConfig& db_;
    const AuthConfig& cfg_;

    static void trim_inplace(std::string& s) {
        auto not_ws = [](unsigned char c){ return !std::isspace(c); };
        s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_ws));
        s.erase(std::find_if(s.rbegin(), s.rend(), not_ws).base(), s.end());
    }
};

} // namespace schichtid
