#pragma once
#include "sqlite3.h"
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace pakcare {

class DatabaseManager {
    sqlite3* db_ = nullptr;
    std::string path_;

public:
    explicit DatabaseManager(std::string path);
    ~DatabaseManager();
    DatabaseManager(const DatabaseManager&) = delete;
    DatabaseManager& operator=(const DatabaseManager&) = delete;

    void initialize();
    nlohmann::json executeQuery(const std::string& sql,
                                const std::vector<std::string>& params = {});
    bool execute(const std::string& sql,
                 const std::vector<std::string>& params = {});
    sqlite3_int64 changes() const;
    std::string lastError() const;
};

} // namespace pakcare
