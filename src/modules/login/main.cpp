// src/modules/login/main.cpp
// SchichtID Login Service — Hosted Login UI + Social OAuth
//
// Serves:
//   GET  /login                          → Login page (HTML)
//   POST /login/start                    → Proxy OTP challenge to auth_service
//   POST /login/verify                   → Proxy OTP verify to auth_service
//   GET  /login/social/{provider}        → Start social OAuth flow
//   GET  /login/social/{provider}/callback → Handle social callback
//   POST /login/social/apple/callback    → Apple Sign In (form POST)
//   GET  /consent                        → OAuth consent page
//   POST /consent/approve                → Approve OAuth scopes
//   POST /consent/deny                   → Deny OAuth scopes
//   GET  /logged-out                     → Post-logout page
//   GET  /error                          → Error page
//   GET  /health                         → Health check (JSON)

#include "../../includes/libs/crow_all.h"
#include "config.h"
#include "routes.h"
#include "services/login_service.h"

int main() {
    crow::SimpleApp app;

    schichtid::LoginConfig cfg = schichtid::LoginConfig::fromEnvOrDefaults();
    schichtid::LoginService svc(cfg);

    schichtid::register_login_routes(app, svc, cfg);

    app.port(cfg.login_port).multithreaded().run();
    return 0;
}
