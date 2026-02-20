#include <chrono>
#include <string>

#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"

#include "./config.h"
#include "../../includes/wsDbConfig/wsDbConfig.h"
#include "./routes.h"
#include "./services/auth_service.h"

int main() {
    crow::SimpleApp app;

    schichtid::AuthConfig cfg = schichtid::AuthConfig::fromEnvOrDefaults();

    schichtid::wsDbConfig db(
        cfg.db.name,
        cfg.db.user,
        cfg.db.pass,
        cfg.db.host,
        cfg.db.port
    );

    schichtid::AuthService auth(db, cfg);
    //routes registration
    schichtid::register_auth_routes(app, auth, cfg);

    app.port(cfg.auth_port).multithreaded().run();
    return 0;
}
