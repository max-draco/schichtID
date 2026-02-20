#include <chrono>
#include <string>

#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"

#include "./config.h"
#include "../../includes/wsDbConfig/wsDbConfig.h"
#include "./routes.h"
#include "./services/totp_service.h"

int main() {
    crow::SimpleApp app;

    schichtid::TotpConfig cfg = schichtid::TotpConfig::fromEnvOrDefaults();

    schichtid::wsDbConfig db(
        cfg.db.name,
        cfg.db.user,
        cfg.db.pass,
        cfg.db.host,
        cfg.db.port
    );

    schichtid::TotpService totp(db, cfg);
    schichtid::register_totp_routes(app, totp, cfg);

    app.port(cfg.totp_port).multithreaded().run();
    return 0;
}
