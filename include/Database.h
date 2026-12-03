#ifndef DATABASE_H
#define DATABASE_H

#include <mysql.h>
#include <string>

struct UserSession {
    int userId = 0;
    std::string username;
    std::string fullName;
    std::string role;
};

/**
 * RAII wrapper for MYSQL_RES* to guarantee mysql_free_result on scope exit.
 */
class MysqlResult {
public:
    MysqlResult() = default;
    explicit MysqlResult(MYSQL_RES* res) : res_(res) {}
    ~MysqlResult();

    MysqlResult(const MysqlResult&) = delete;
    MysqlResult& operator=(const MysqlResult&) = delete;

    MysqlResult(MysqlResult&& other) noexcept;
    MysqlResult& operator=(MysqlResult&& other) noexcept;

    bool valid() const { return res_ != nullptr; }
    unsigned long long numRows() const;
    unsigned int numFields() const;
    MYSQL_ROW fetchRow();

private:
    MYSQL_RES* res_ = nullptr;
};

/**
 * RAII MySQL/MariaDB C API wrapper for XAMPP MySQL connectivity and safe querying.
 */
class Database {
public:
    Database() = default;
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool connect(const std::string& host = "127.0.0.1",
                 const std::string& user = "root",
                 const std::string& password = "",
                 const std::string& dbName = "academic_risk_db",
                 unsigned int port = 3306);

    void disconnect();
    bool isConnected() const { return connected_ && conn_ != nullptr; }

    std::string escapeString(const std::string& input) const;
    bool execute(const std::string& sql);
    MysqlResult query(const std::string& sql);

    unsigned long long lastInsertId() const;
    unsigned long long affectedRows() const;
    std::string lastError() const { return lastError_; }

    bool authenticateUser(const std::string& username,
                          const std::string& password,
                          UserSession& outSession);

private:
    MYSQL* conn_ = nullptr;
    bool connected_ = false;
    std::string lastError_;
};

#endif // DATABASE_H
