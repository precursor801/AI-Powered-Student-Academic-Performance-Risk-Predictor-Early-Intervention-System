/**
 * @file Database.cpp
 * @brief Implementation of MysqlResult (RAII result handle) and Database (MySQL C API wrapper).
 *
 * Bridges modern C++17 (RAII, move semantics, std::string) with the C-based
 * MariaDB/MySQL client library (`<mysql.h>`).
 */

#include "Database.h"

#include <cstdlib>
#include <iostream>
#include <vector>

// ============================================================================
// MysqlResult Implementation
// ============================================================================

/**
 * @brief Destructor: automatically releases MySQL result memory when MysqlResult goes out of scope.
 */
MysqlResult::~MysqlResult() {
    if (res_ != nullptr) {
        mysql_free_result(res_);
        res_ = nullptr;
    }
}

/**
 * @brief Move constructor: transfers ownership of `other.res_` and nulls out the source pointer
 *        so the source's destructor will not double-free the result set.
 */
MysqlResult::MysqlResult(MysqlResult&& other) noexcept : res_(other.res_) {
    other.res_ = nullptr;
}

/**
 * @brief Move assignment operator: frees any currently held result set before taking ownership
 *        of `other.res_`. Guards against self-assignment (`this != &other`).
 */
MysqlResult& MysqlResult::operator=(MysqlResult&& other) noexcept {
    if (this != &other) {
        if (res_ != nullptr) {
            mysql_free_result(res_);
        }
        res_ = other.res_;
        other.res_ = nullptr;
    }
    return *this;
}

/**
 * @brief Returns the number of rows fetched by `mysql_store_result`.
 */
unsigned long long MysqlResult::numRows() const {
    return res_ ? mysql_num_rows(res_) : 0ULL;
}

/**
 * @brief Returns the number of columns in each row of the result set.
 */
unsigned int MysqlResult::numFields() const {
    return res_ ? mysql_num_fields(res_) : 0U;
}

/**
 * @brief Advances to and returns the next row (`MYSQL_ROW`, i.e., `char**`).
 *        Note: SQL NULL values are represented as `nullptr` in `row[col]`.
 */
MYSQL_ROW MysqlResult::fetchRow() {
    return res_ ? mysql_fetch_row(res_) : nullptr;
}

// ============================================================================
// Database Implementation
// ============================================================================

/**
 * @brief Destructor: guarantees the MySQL socket/handle is closed on exit.
 */
Database::~Database() {
    disconnect();
}

/**
 * @brief Initializes a `MYSQL*` handle and connects to the MySQL/MariaDB server.
 *
 * Also configures TLS options for local XAMPP compatibility and sets the connection
 * character set to `utf8mb4` so international names and symbols round-trip cleanly.
 */
bool Database::connect(const std::string& host,
                       const std::string& user,
                       const std::string& password,
                       const std::string& dbName,
                       unsigned int port) {
    // Close any prior connection before attempting a new one
    disconnect();

    conn_ = mysql_init(nullptr);
    if (conn_ == nullptr) {
        lastError_ = "mysql_init() failed (out of memory).";
        return false;
    }

    // MariaDB Connector/C 3.4+ enforces TLS/SSL by default, while local XAMPP MySQL does not enable SSL.
    my_bool disableSsl = 0;
    mysql_options(conn_, MYSQL_OPT_SSL_ENFORCE, &disableSsl);
    mysql_options(conn_, MYSQL_OPT_SSL_VERIFY_SERVER_CERT, &disableSsl);

    const char* passPtr = password.empty() ? "" : password.c_str();
    if (mysql_real_connect(conn_,
                           host.c_str(),
                           user.c_str(),
                           passPtr,
                           dbName.c_str(),
                           port,
                           nullptr, // unix_socket (not needed for TCP 127.0.0.1)
                           0) == nullptr) {
        lastError_ = mysql_error(conn_);
        mysql_close(conn_);
        conn_ = nullptr;
        connected_ = false;
        return false;
    }

    // Use utf8mb4 to match the schema's CHARACTER SET utf8mb4
    mysql_set_character_set(conn_, "utf8mb4");
    connected_ = true;
    lastError_.clear();
    return true;
}

/**
 * @brief Closes the active MySQL connection and resets state flags.
 */
void Database::disconnect() {
    if (conn_ != nullptr) {
        mysql_close(conn_);
        conn_ = nullptr;
    }
    connected_ = false;
}

/**
 * @brief Escapes quotes, backslashes, and control bytes in `input` for safe SQL embedding.
 *
 * Allocates `2 * N + 1` bytes as required by the MySQL C API documentation
 * (worst case: every character is escaped, plus the null terminator).
 */
std::string Database::escapeString(const std::string& input) const {
    if (!isConnected()) {
        return input;
    }
    std::vector<char> buffer(input.size() * 2 + 1, '\0');
    unsigned long len = mysql_real_escape_string(conn_, buffer.data(), input.c_str(),
                                                 static_cast<unsigned long>(input.size()));
    return std::string(buffer.data(), len);
}

/**
 * @brief Executes a non-SELECT statement (INSERT, UPDATE, DELETE, START TRANSACTION, etc.).
 * @return true on success; false on error (check `lastError()`).
 */
bool Database::execute(const std::string& sql) {
    if (!isConnected()) {
        lastError_ = "Database is not connected.";
        return false;
    }
    if (mysql_query(conn_, sql.c_str()) != 0) {
        lastError_ = mysql_error(conn_);
        return false;
    }
    lastError_.clear();
    return true;
}

/**
 * @brief Executes a SELECT statement and buffers all rows client-side via `mysql_store_result`.
 *
 * Returning a `MysqlResult` wrapper ensures `mysql_free_result` is always called.
 * If the query fails, returns an invalid `MysqlResult` (`valid() == false`) and sets `lastError_`.
 */
MysqlResult Database::query(const std::string& sql) {
    if (!isConnected()) {
        lastError_ = "Database is not connected.";
        return MysqlResult();
    }
    if (mysql_query(conn_, sql.c_str()) != 0) {
        lastError_ = mysql_error(conn_);
        return MysqlResult();
    }
    MYSQL_RES* raw = mysql_store_result(conn_);
    // mysql_store_result returns nullptr if the query returned no result set OR if an error occurred;
    // mysql_field_count != 0 distinguishes an actual error on a SELECT query.
    if (raw == nullptr && mysql_field_count(conn_) != 0) {
        lastError_ = mysql_error(conn_);
        return MysqlResult();
    }
    lastError_.clear();
    return MysqlResult(raw);
}

/**
 * @brief Returns the AUTO_INCREMENT ID generated by the previous INSERT on this connection.
 */
unsigned long long Database::lastInsertId() const {
    return isConnected() ? mysql_insert_id(conn_) : 0ULL;
}

/**
 * @brief Returns the number of rows matched/modified by the previous DML statement.
 */
unsigned long long Database::affectedRows() const {
    return isConnected() ? mysql_affected_rows(conn_) : 0ULL;
}

/**
 * @brief Checks `INFORMATION_SCHEMA` and applies any missing non-destructive schema
 *        migrations (such as adding `students.advisor_id` on older databases).
 */
bool Database::ensureSchemaUpdates() {
    if (!isConnected()) {
        return false;
    }

    MysqlResult colCheck = query(
        "SELECT COUNT(*) FROM INFORMATION_SCHEMA.COLUMNS "
        "WHERE TABLE_SCHEMA = DATABASE() "
        "AND TABLE_NAME = 'students' "
        "AND COLUMN_NAME = 'advisor_id'");
    if (!colCheck.valid()) {
        return false;
    }

    MYSQL_ROW row = colCheck.fetchRow();
    int exists = (row && row[0]) ? std::atoi(row[0]) : 0;
    if (exists == 0) {
        if (!execute("ALTER TABLE students ADD COLUMN advisor_id INT DEFAULT NULL AFTER actual_outcome")) {
            return false;
        }
        // Best-effort foreign key addition (ON DELETE SET NULL keeps students if advisor is removed)
        (void)execute(
            "ALTER TABLE students ADD CONSTRAINT fk_students_advisor "
            "FOREIGN KEY (advisor_id) REFERENCES users(user_id) ON DELETE SET NULL");
    }
    return true;
}

/**
 * @brief Checks login credentials against the `users` table and populates `outSession`.
 *
 * Uses `escapeString` on both username and password to prevent SQL injection.
 */
bool Database::authenticateUser(const std::string& username,
                                const std::string& password,
                                UserSession& outSession) {
    std::string escUser = escapeString(username);
    std::string escPass = escapeString(password);
    std::string sql =
        "SELECT user_id, username, full_name, role "
        "FROM users "
        "WHERE username = '" + escUser + "' AND password = '" + escPass + "' "
        "LIMIT 1";

    MysqlResult res = query(sql);
    if (!res.valid()) {
        return false;
    }
    MYSQL_ROW row = res.fetchRow();
    if (row == nullptr) {
        return false; // No matching username/password pair
    }

    outSession.userId   = row[0] ? std::atoi(row[0]) : 0;
    outSession.username = row[1] ? row[1] : "";
    outSession.fullName = row[2] ? row[2] : "";
    outSession.role     = row[3] ? row[3] : "ADVISOR";
    return true;
}
