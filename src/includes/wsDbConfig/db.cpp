#include "wsDbConfig.h"

#include <iostream>
#include <stdexcept>

namespace schichtid {

wsDbConfig::wsDbConfig(const std::string& dbname,
                       const std::string& user,
                       const std::string& password,
                       const std::string& host,
                       int port)
    : dbname_(dbname),
      user_(user),
      password_(password),
      host_(host),
      port_(port) {

    const std::string conn_str =
        "dbname=" + dbname_ +
        " user=" + user_ +
        " password=" + password_ +
        " host=" + host_ +
        " port=" + std::to_string(port_);

    try {
        conn_ = new pqxx::connection(conn_str);

        if (conn_->is_open()) {
            std::cout << "[wsDbConfig] connected to database\n";
        } else {
            std::cerr << "[wsDbConfig] failed to open connection\n";
        }
    } catch (const std::exception& e) {
        std::cerr << "[wsDbConfig] exception: " << e.what() << "\n";
        conn_ = nullptr;
    }
}

wsDbConfig::~wsDbConfig() {
    try {
        if (conn_) {
            if (conn_->is_open()) {
                conn_->close();
            }
            delete conn_;
            conn_ = nullptr;
        }
    } catch (...) {
        // never throw from destructor
    }
}

pqxx::connection& wsDbConfig::conn() {
    if (!conn_) {
        throw std::runtime_error("wsDbConfig: connection not initialized");
    }
    if (!conn_->is_open()) {
        throw std::runtime_error("wsDbConfig: connection not open");
    }
    return *conn_;
}

bool wsDbConfig::isConnected() const {
    return conn_ && conn_->is_open();
}

} // namespace schichtid
