#include <chrono>
#include <string>

#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"

#include "./config.h"
#include "../../includes/wsDbConfig/wsDbConfig.h"
#include "./routes.h"
#include "./services/oauth_service.h"

int main() {
    crow::SimpleApp app;

    schichtid::OAuthConfig cfg = schichtid::OAuthConfig::fromEnvOrDefaults();

    schichtid::wsDbConfig db(
        cfg.db.name,
        cfg.db.user,
        cfg.db.pass,
        cfg.db.host,
        cfg.db.port
    );

    schichtid::OAuthService oauth(db, cfg);
    schichtid::register_oauth_routes(app, oauth, cfg);

    app.port(cfg.oauth_port).multithreaded().run();
    return 0;
}
