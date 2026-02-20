#include <chrono>
#include <string>

#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"

#include "./config.h"
#include "../../includes/wsDbConfig/wsDbConfig.h"
#include "./routes.h"
#include "./services/keys_service.h"

int main() {
    crow::SimpleApp app;

    schichtid::KeysConfig cfg = schichtid::KeysConfig::fromEnvOrDefaults();

    schichtid::wsDbConfig db(
        cfg.db.name,
        cfg.db.user,
        cfg.db.pass,
        cfg.db.host,
        cfg.db.port
    );

    schichtid::KeysService keys(db, cfg);
    schichtid::register_keys_routes(app, keys, cfg);

    app.port(cfg.keys_port).multithreaded().run();
    return 0;
}
