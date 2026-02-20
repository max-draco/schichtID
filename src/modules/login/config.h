#pragma once
#include <cstdlib>
#include <string>
#include <vector>

namespace schichtid {

struct LoginConfig {
    int login_port{18088};

    // Auth service (internal)
    std::string auth_base_url{"http://127.0.0.1:18081"};
    std::string oauth_base_url{"http://127.0.0.1:18084"};

    // Cookie (mirrors auth_service settings)
    std::string cookie_name{"schichtid_session"};
    std::string cookie_domain{".theschicht.com"};
    std::string cookie_same_site{"Lax"};
    bool cookie_secure{true};
    bool cookie_http_only{true};
    int session_ttl_seconds{1209600};

    // Branding
    std::string brand_name{"SchichtID"};
    std::string brand_tagline{"Secure Identity Platform"};
    std::string brand_logo_url{""};
    std::string brand_primary_color{"#6366f1"};
    std::string brand_accent_color{"#8b5cf6"};
    bool brand_dark_mode{true};
    std::string terms_url{""};
    std::string privacy_url{""};

    // CORS
    std::string cors_origins{"https://theschicht.com,https://login.theschicht.com"};
    bool cors_credentials{true};

    // CSRF
    bool csrf_enabled{true};
    std::string csrf_secret{"CHANGE_ME_CSRF_SECRET"};

    // Redirect defaults
    std::string default_redirect_uri{"/"};
    std::string logged_out_redirect{"/"};

    // Social providers — enabled flags
    bool google_enabled{false};
    std::string google_client_id{""};
    std::string google_client_secret{""};
    std::string google_scopes{"openid email profile"};

    bool apple_enabled{false};
    std::string apple_client_id{""};
    std::string apple_team_id{""};
    std::string apple_key_id{""};
    std::string apple_private_key_path{""};
    std::string apple_scopes{"name email"};

    bool facebook_enabled{false};
    std::string facebook_app_id{""};
    std::string facebook_app_secret{""};
    std::string facebook_api_version{"v19.0"};
    std::string facebook_scopes{"email public_profile"};

    bool github_enabled{false};
    std::string github_client_id{""};
    std::string github_client_secret{""};
    std::string github_scopes{"read:user user:email"};
    std::string github_allow_orgs{""};

    bool microsoft_enabled{false};
    std::string microsoft_client_id{""};
    std::string microsoft_client_secret{""};
    std::string microsoft_tenant_id{"common"};
    std::string microsoft_scopes{"openid email profile User.Read"};

    bool discord_enabled{false};
    std::string discord_client_id{""};
    std::string discord_client_secret{""};
    std::string discord_scopes{"identify email"};
    std::string discord_guild_id{""};

    bool linkedin_enabled{false};
    std::string linkedin_client_id{""};
    std::string linkedin_client_secret{""};
    std::string linkedin_scopes{"openid profile email"};

    bool twitter_enabled{false};
    std::string twitter_client_id{""};
    std::string twitter_client_secret{""};
    std::string twitter_scopes{"users.read tweet.read offline.access"};

    bool slack_enabled{false};
    std::string slack_client_id{""};
    std::string slack_client_secret{""};
    std::string slack_scopes{"openid email profile"};
    std::string slack_workspace{""};

    bool whatsapp_enabled{false};

    // Public base URL for building callback URIs
    std::string public_base_url{"https://login.theschicht.com"};

    static std::string e(const char* k, const std::string& def = "") {
        const char* v = std::getenv(k); return v ? std::string(v) : def;
    }
    static bool eb(const char* k, bool def) {
        const char* v = std::getenv(k);
        if (!v) return def;
        return std::string(v) == "1" || std::string(v) == "true";
    }
    static int ei(const char* k, int def) {
        const char* v = std::getenv(k);
        try { return v ? std::stoi(v) : def; } catch (...) { return def; }
    }

    static LoginConfig fromEnvOrDefaults() {
        LoginConfig c;

        c.login_port = ei("SCHICHTID_LOGIN_PORT", c.login_port);

        // Internal service URLs (constructed from ports if not overridden)
        std::string auth_port     = e("SCHICHTID_AUTH_PORT", "18081");
        std::string oauth_port    = e("SCHICHTID_OAUTH_PORT", "18084");
        c.auth_base_url  = "http://127.0.0.1:" + auth_port;
        c.oauth_base_url = "http://127.0.0.1:" + oauth_port;

        // Cookie
        c.cookie_name      = e("SCHICHTID_SESSION_COOKIE_NAME", c.cookie_name);
        c.cookie_domain    = e("COOKIE_DOMAIN", c.cookie_domain);
        c.cookie_same_site = e("SCHICHTID_COOKIE_SAMESITE", c.cookie_same_site);
        c.cookie_secure    = eb("SCHICHTID_COOKIE_SECURE", true);
        c.cookie_http_only = eb("SCHICHTID_COOKIE_HTTP_ONLY", true);
        c.session_ttl_seconds = ei("SCHICHTID_SESSION_TTL_SECONDS", c.session_ttl_seconds);

        // Branding
        c.brand_name          = e("SCHICHTID_LOGIN_BRAND_NAME",          c.brand_name);
        c.brand_tagline       = e("SCHICHTID_LOGIN_BRAND_TAGLINE",       c.brand_tagline);
        c.brand_logo_url      = e("SCHICHTID_LOGIN_BRAND_LOGO_URL",      "");
        c.brand_primary_color = e("SCHICHTID_LOGIN_BRAND_PRIMARY_COLOR", c.brand_primary_color);
        c.brand_accent_color  = e("SCHICHTID_LOGIN_BRAND_ACCENT_COLOR",  c.brand_accent_color);
        c.brand_dark_mode     = eb("SCHICHTID_LOGIN_BRAND_DARK_MODE",    true);
        c.terms_url           = e("SCHICHTID_LOGIN_TERMS_URL",           "");
        c.privacy_url         = e("SCHICHTID_LOGIN_PRIVACY_URL",         "");

        // CORS & CSRF
        c.cors_origins  = e("SCHICHTID_CORS_ORIGINS", c.cors_origins);
        c.cors_credentials = eb("SCHICHTID_CORS_CREDENTIALS", true);
        c.csrf_enabled  = eb("SCHICHTID_CSRF_ENABLED", true);
        c.csrf_secret   = e("SCHICHTID_CSRF_SECRET",   c.csrf_secret);

        // Public URL
        c.public_base_url = e("PUBLIC_LOGIN_URL", c.public_base_url);

        // Social providers
        c.google_enabled       = eb("SCHICHTID_GOOGLE_ENABLED",    false);
        c.google_client_id     = e("SCHICHTID_GOOGLE_CLIENT_ID",   "");
        c.google_client_secret = e("SCHICHTID_GOOGLE_CLIENT_SECRET","");

        c.apple_enabled           = eb("SCHICHTID_APPLE_ENABLED",     false);
        c.apple_client_id         = e("SCHICHTID_APPLE_CLIENT_ID",    "");
        c.apple_team_id           = e("SCHICHTID_APPLE_TEAM_ID",      "");
        c.apple_key_id            = e("SCHICHTID_APPLE_KEY_ID",       "");
        c.apple_private_key_path  = e("SCHICHTID_APPLE_PRIVATE_KEY_PATH", "");

        c.facebook_enabled     = eb("SCHICHTID_FACEBOOK_ENABLED",   false);
        c.facebook_app_id      = e("SCHICHTID_FACEBOOK_APP_ID",     "");
        c.facebook_app_secret  = e("SCHICHTID_FACEBOOK_APP_SECRET", "");
        c.facebook_api_version = e("SCHICHTID_FACEBOOK_API_VERSION","v19.0");

        c.github_enabled       = eb("SCHICHTID_GITHUB_ENABLED",     false);
        c.github_client_id     = e("SCHICHTID_GITHUB_CLIENT_ID",    "");
        c.github_client_secret = e("SCHICHTID_GITHUB_CLIENT_SECRET","");
        c.github_allow_orgs    = e("SCHICHTID_GITHUB_ALLOW_ORGS",   "");

        c.microsoft_enabled       = eb("SCHICHTID_MICROSOFT_ENABLED",      false);
        c.microsoft_client_id     = e("SCHICHTID_MICROSOFT_CLIENT_ID",     "");
        c.microsoft_client_secret = e("SCHICHTID_MICROSOFT_CLIENT_SECRET", "");
        c.microsoft_tenant_id     = e("SCHICHTID_MICROSOFT_TENANT_ID",     "common");

        c.discord_enabled       = eb("SCHICHTID_DISCORD_ENABLED",    false);
        c.discord_client_id     = e("SCHICHTID_DISCORD_CLIENT_ID",   "");
        c.discord_client_secret = e("SCHICHTID_DISCORD_CLIENT_SECRET","");
        c.discord_guild_id      = e("SCHICHTID_DISCORD_GUILD_ID",    "");

        c.linkedin_enabled       = eb("SCHICHTID_LINKEDIN_ENABLED",      false);
        c.linkedin_client_id     = e("SCHICHTID_LINKEDIN_CLIENT_ID",     "");
        c.linkedin_client_secret = e("SCHICHTID_LINKEDIN_CLIENT_SECRET", "");

        c.twitter_enabled       = eb("SCHICHTID_TWITTER_ENABLED",    false);
        c.twitter_client_id     = e("SCHICHTID_TWITTER_CLIENT_ID",   "");
        c.twitter_client_secret = e("SCHICHTID_TWITTER_CLIENT_SECRET","");

        c.slack_enabled       = eb("SCHICHTID_SLACK_ENABLED",     false);
        c.slack_client_id     = e("SCHICHTID_SLACK_CLIENT_ID",    "");
        c.slack_client_secret = e("SCHICHTID_SLACK_CLIENT_SECRET","");
        c.slack_workspace     = e("SCHICHTID_SLACK_WORKSPACE",    "");

        c.whatsapp_enabled = eb("SCHICHTID_WHATSAPP_ENABLED", false);

        return c;
    }
};

} // namespace schichtid
