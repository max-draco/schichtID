#include <chrono>
#include <string>

#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"

#include "./config.h"
#include "../../includes/wsDbConfig/wsDbConfig.h"
#include "./routes.h"
#include "./services/identity_service.h"

int main() {
    crow::SimpleApp app;

    schichtid::IdentityConfig cfg = schichtid::IdentityConfig::fromEnvOrDefaults();

    schichtid::wsDbConfig db(
        cfg.db.name,
        cfg.db.user,
        cfg.db.pass,
        cfg.db.host,
        cfg.db.port
    );

    schichtid::IdentityService identity(db, cfg);
    schichtid::register_identity_routes(app, identity, cfg);

    app.port(cfg.identity_port).multithreaded().run();
    return 0;
}
