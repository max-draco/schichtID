#include <chrono>
#include <string>

#include "../../includes/libs/crow_all.h"
#include "../../includes/libs/json.hpp"

#include "./config.h"
#include "../../includes/wsDbConfig/wsDbConfig.h"
#include "./routes.h"
#include "./services/audit_service.h"

int main() {
    crow::SimpleApp app;

    schichtid::AuditConfig cfg = schichtid::AuditConfig::fromEnvOrDefaults();

    schichtid::wsDbConfig db(
        cfg.db.name,
        cfg.db.user,
        cfg.db.pass,
        cfg.db.host,
        cfg.db.port
    );

    schichtid::AuditService audit(db, cfg);
    schichtid::register_audit_routes(app, audit, cfg);

    app.port(cfg.audit_port).multithreaded().run();
    return 0;
}
