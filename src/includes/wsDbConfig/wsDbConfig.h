#pragma once
#include <string>
#include <pqxx/pqxx>

namespace schichtid {

class wsDbConfig {
public:
    wsDbConfig(
        const std::string& dbname,
        const std::string& user,
        const std::string& password,
        const std::string& host,
        int port
    );

    ~wsDbConfig();

    // Used as: pqxx::work w(db.conn());
    pqxx::connection& conn();

    bool isConnected() const;

private:
    std::string dbname_;
    std::string user_;
    std::string password_;
    std::string host_;
    int port_{5432};

    pqxx::connection* conn_{nullptr};
};

} // namespace schichtid
