/**
 * @file UserManager.cpp
 * @brief Implementation of Module 1.1: User Account & Security Management.
 *
 * Provides:
 *   - Self-service password change (available to both ADVISOR and ADMIN).
 *   - Admin-only user management (View, Create, Update/Reset Password/Role, Delete).
 *   - Safety invariants preventing an admin from deleting/demoting themselves or the
 *     last remaining ADMIN account in the system.
 */

#include "UserManager.h"
#include "ConsoleUtils.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>

UserManager::UserManager(Database& db) : db_(db) {}

/**
 * @brief Loads all accounts (excluding passwords) from the `users` table.
 */
std::vector<UserAccount> UserManager::fetchUsers() {
    std::vector<UserAccount> list;
    const std::string sql =
        "SELECT user_id, username, full_name, role "
        "FROM users ORDER BY user_id ASC";

    MysqlResult res = db_.query(sql);
    if (!res.valid()) {
        std::cout << ConsoleUI::RED << "  Query error: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
        return list;
    }

    MYSQL_ROW row;
    while ((row = res.fetchRow()) != nullptr) {
        UserAccount u;
        u.userId   = row[0] ? std::atoi(row[0]) : 0;
        u.username = row[1] ? row[1] : "";
        u.fullName = row[2] ? row[2] : "";
        u.role     = row[3] ? row[3] : "ADVISOR";
        list.push_back(u);
    }
    return list;
}

/**
 * @brief Looks up a user account by numeric `user_id` or case-insensitive `username`.
 *        Returns `std::nullopt` if no matching user exists.
 */
std::optional<UserAccount> UserManager::findUserByIdOrUsername(const std::string& key) {
    std::string trimmed = ConsoleUI::trim(key);
    if (trimmed.empty()) {
        return std::nullopt;
    }

    // Check if the search key consists purely of digits (could be a user_id OR numeric username)
    bool allDigits = std::all_of(trimmed.begin(), trimmed.end(), [](unsigned char ch) {
        return std::isdigit(ch) != 0;
    });

    std::ostringstream sql;
    sql << "SELECT user_id, username, full_name, role FROM users WHERE ";
    if (allDigits) {
        sql << "user_id = " << trimmed << " OR LOWER(username) = LOWER('"
            << db_.escapeString(trimmed) << "')";
    } else {
        sql << "LOWER(username) = LOWER('" << db_.escapeString(trimmed) << "')";
    }
    sql << " LIMIT 1";

    MysqlResult res = db_.query(sql.str());
    if (!res.valid()) {
        return std::nullopt;
    }
    MYSQL_ROW row = res.fetchRow();
    if (row == nullptr) {
        return std::nullopt;
    }

    UserAccount u;
    u.userId   = row[0] ? std::atoi(row[0]) : 0;
    u.username = row[1] ? row[1] : "";
    u.fullName = row[2] ? row[2] : "";
    u.role     = row[3] ? row[3] : "ADVISOR";
    return u;
}

/**
 * @brief Counts how many accounts currently hold the `ADMIN` role.
 *        Used to guarantee the system is never left without an administrator.
 */
int UserManager::countAdmins() {
    MysqlResult res = db_.query("SELECT COUNT(*) FROM users WHERE role = 'ADMIN'");
    if (!res.valid()) {
        return 0;
    }
    MYSQL_ROW row = res.fetchRow();
    return (row && row[0]) ? std::atoi(row[0]) : 0;
}

/**
 * @brief Displays a formatted table of all registered system users with color-coded roles.
 */
void UserManager::listUsers() {
    ConsoleUI::printSubHeader("Registered System Users");
    auto users = fetchUsers();
    if (users.empty()) {
        std::cout << ConsoleUI::YELLOW << "  No users found.\n" << ConsoleUI::RESET;
        return;
    }

    std::cout << "\n" << ConsoleUI::BOLD
              << std::left
              << std::setw(6)  << "ID"
              << std::setw(18) << "Username"
              << std::setw(36) << "Full Name"
              << "Role"
              << ConsoleUI::RESET << "\n"
              << std::string(72, '-') << "\n";

    for (const auto& u : users) {
        const char* roleColor = (u.role == "ADMIN") ? ConsoleUI::MAGENTA : ConsoleUI::CYAN;
        std::cout << std::left
                  << std::setw(6)  << u.userId
                  << std::setw(18) << ConsoleUI::truncateText(u.username, 16)
                  << std::setw(36) << ConsoleUI::truncateText(u.fullName, 34)
                  << roleColor << u.role << ConsoleUI::RESET << "\n";
    }
    std::cout << std::string(72, '-') << "\n"
              << "  Total accounts: " << users.size() << "\n";
}

/**
 * @brief Lets the currently logged-in user update their own password after verifying
 *        their existing password and confirming the new one (minimum 4 characters).
 */
void UserManager::changeOwnPassword(const UserSession& session) {
    ConsoleUI::printSubHeader("Change My Password (" + session.username + ")");

    std::string currentPwd = ConsoleUI::readPassword("  Current Password     : ");
    if (currentPwd.empty() && std::cin.eof()) return;

    // Re-authenticate against DB to confirm the user knows their current password
    UserSession verifySession;
    if (!db_.authenticateUser(session.username, currentPwd, verifySession)) {
        std::cout << ConsoleUI::RED << "  Current password is incorrect.\n"
                  << ConsoleUI::RESET;
        return;
    }

    std::string newPwd = ConsoleUI::readPassword("  New Password         : ");
    if (newPwd.empty() && std::cin.eof()) return;
    if (newPwd.size() < 4) {
        std::cout << ConsoleUI::RED << "  Password must be at least 4 characters.\n"
                  << ConsoleUI::RESET;
        return;
    }

    std::string confirmPwd = ConsoleUI::readPassword("  Confirm New Password : ");
    if (newPwd != confirmPwd) {
        std::cout << ConsoleUI::RED << "  Passwords do not match. Password unchanged.\n"
                  << ConsoleUI::RESET;
        return;
    }

    std::ostringstream sql;
    sql << "UPDATE users SET password = '" << db_.escapeString(newPwd)
        << "' WHERE user_id = " << session.userId;

    if (db_.execute(sql.str())) {
        std::cout << ConsoleUI::GREEN << "\n  [OK] Password updated successfully.\n"
                  << ConsoleUI::RESET;
    } else {
        std::cout << ConsoleUI::RED << "  Failed to update password: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
    }
}

/**
 * @brief Admin-only: creates a new ADVISOR or ADMIN account after validating uniqueness,
 *        column length bounds, minimum password length, and password confirmation.
 */
void UserManager::createUser() {
    ConsoleUI::printSubHeader("Create New Advisor / Admin Account");

    std::string username = ConsoleUI::readLine("  Username (max 50 chars): ");
    if (username.empty() && std::cin.eof()) return;
    if (username.size() > 50) {
        username = username.substr(0, 50); // Enforce VARCHAR(50) schema limit
    }

    if (findUserByIdOrUsername(username).has_value()) {
        std::cout << ConsoleUI::RED << "  Username '" << username << "' already exists.\n"
                  << ConsoleUI::RESET;
        return;
    }

    std::string fullName = ConsoleUI::readLine("  Full Name              : ");
    if (fullName.size() > 100) {
        fullName = fullName.substr(0, 100); // Enforce VARCHAR(100) schema limit
    }

    std::cout << "  Role: [1] ADVISOR (Standard Academic Advisor)  [2] ADMIN (Full Access)\n";
    int roleChoice = ConsoleUI::readInt("  Select role [1-2]: ", 1, 2);
    std::string role = (roleChoice == 2) ? "ADMIN" : "ADVISOR";

    std::string pwd = ConsoleUI::readPassword("  Initial Password       : ");
    if (pwd.empty() && std::cin.eof()) return;
    if (pwd.size() < 4) {
        std::cout << ConsoleUI::RED << "  Password must be at least 4 characters.\n"
                  << ConsoleUI::RESET;
        return;
    }
    std::string confirmPwd = ConsoleUI::readPassword("  Confirm Password       : ");
    if (pwd != confirmPwd) {
        std::cout << ConsoleUI::RED << "  Passwords do not match. Account not created.\n"
                  << ConsoleUI::RESET;
        return;
    }

    std::ostringstream sql;
    sql << "INSERT INTO users (username, password, full_name, role) VALUES ('"
        << db_.escapeString(username) << "', '"
        << db_.escapeString(pwd) << "', '"
        << db_.escapeString(fullName) << "', '"
        << role << "')";

    if (db_.execute(sql.str())) {
        std::cout << ConsoleUI::GREEN << "\n  [OK] User '" << username << "' (" << role
                  << ") created with User ID #" << db_.lastInsertId() << ".\n"
                  << ConsoleUI::RESET;
    } else {
        std::cout << ConsoleUI::RED << "  Failed to create user: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
    }
}

/**
 * @brief Admin-only: edits an existing user's full name, role, and/or password.
 *
 * Includes two safety guards:
 *   1. An admin cannot demote their own currently active session.
 *   2. The last remaining ADMIN in the database cannot be demoted to ADVISOR.
 */
void UserManager::updateUser(const UserSession& session) {
    ConsoleUI::printSubHeader("Reset User Password / Change Role");
    listUsers();

    std::string key = ConsoleUI::readLine("\n  Enter User ID or Username to edit (0 to cancel): ");
    if (key == "0" || (key.empty() && std::cin.eof())) return;

    auto opt = findUserByIdOrUsername(key);
    if (!opt.has_value()) {
        std::cout << ConsoleUI::RED << "  User '" << key << "' not found.\n"
                  << ConsoleUI::RESET;
        return;
    }

    UserAccount target = *opt;
    std::cout << "\n  Selected: " << target.username << " - " << target.fullName
              << " [" << target.role << "]\n";

    std::string newName = ConsoleUI::readLine("  New Full Name (Enter to keep current): ", true);
    if (!newName.empty()) {
        target.fullName = (newName.size() > 100) ? newName.substr(0, 100) : newName;
    }

    std::cout << "  Role: [1] ADVISOR  [2] ADMIN  [3] Keep Current (" << target.role << ")\n";
    int roleChoice = ConsoleUI::readInt("  Select role [1-3]: ", 1, 3);
    std::string newRole = target.role;
    if (roleChoice == 1) newRole = "ADVISOR";
    else if (roleChoice == 2) newRole = "ADMIN";

    // Prevent accidental lock-out of administrative access
    if (target.role == "ADMIN" && newRole != "ADMIN") {
        if (target.userId == session.userId) {
            std::cout << ConsoleUI::YELLOW
                      << "  Cannot demote your own active ADMIN session; keeping ADMIN.\n"
                      << ConsoleUI::RESET;
            newRole = "ADMIN";
        } else if (countAdmins() <= 1) {
            std::cout << ConsoleUI::YELLOW
                      << "  Cannot demote the last ADMIN account; keeping ADMIN.\n"
                      << ConsoleUI::RESET;
            newRole = "ADMIN";
        }
    }

    std::string newPwd = ConsoleUI::readPassword("  New Password (Enter to keep current): ", true);
    if (!newPwd.empty() && newPwd.size() < 4) {
        std::cout << ConsoleUI::RED << "  Password too short (min 4 chars). Password not changed.\n"
                  << ConsoleUI::RESET;
        newPwd.clear();
    }

    // Dynamically construct the UPDATE query, including `password` only if a valid new one was given
    std::ostringstream sql;
    sql << "UPDATE users SET "
        << "full_name = '" << db_.escapeString(target.fullName) << "', "
        << "role = '" << newRole << "'";
    if (!newPwd.empty()) {
        sql << ", password = '" << db_.escapeString(newPwd) << "'";
    }
    sql << " WHERE user_id = " << target.userId;

    if (db_.execute(sql.str())) {
        std::cout << ConsoleUI::GREEN << "\n  [OK] User '" << target.username
                  << "' updated.\n" << ConsoleUI::RESET;
    } else {
        std::cout << ConsoleUI::RED << "  Update failed: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
    }
}

/**
 * @brief Admin-only: permanently removes a user account after confirmation.
 *        Blocks deleting the logged-in user or the last remaining ADMIN.
 */
void UserManager::deleteUser(const UserSession& session) {
    ConsoleUI::printSubHeader("Delete User Account");
    listUsers();

    std::string key = ConsoleUI::readLine("\n  Enter User ID or Username to delete (0 to cancel): ");
    if (key == "0" || (key.empty() && std::cin.eof())) return;

    auto opt = findUserByIdOrUsername(key);
    if (!opt.has_value()) {
        std::cout << ConsoleUI::RED << "  User '" << key << "' not found.\n"
                  << ConsoleUI::RESET;
        return;
    }

    if (opt->userId == session.userId) {
        std::cout << ConsoleUI::RED << "  Cannot delete the currently logged-in account.\n"
                  << ConsoleUI::RESET;
        return;
    }

    if (opt->role == "ADMIN" && countAdmins() <= 1) {
        std::cout << ConsoleUI::RED << "  Cannot delete the last remaining ADMIN account.\n"
                  << ConsoleUI::RESET;
        return;
    }

    if (!ConsoleUI::confirmAction("  Confirm deletion of user '" + opt->username + "'?")) {
        std::cout << "  Deletion cancelled.\n";
        return;
    }

    if (db_.execute("DELETE FROM users WHERE user_id = " + std::to_string(opt->userId))) {
        std::cout << ConsoleUI::GREEN << "  [OK] User account deleted.\n" << ConsoleUI::RESET;
    } else {
        std::cout << ConsoleUI::RED << "  Delete failed: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
    }
}

/**
 * @brief Admin-only: after re-verifying the logged-in ADMIN's password, displays
 *        the credentials (username & password) of all ADVISOR-tier accounts.
 *        ADMIN passwords are intentionally excluded.
 */
void UserManager::viewAdvisorPasswords(const UserSession& session) {
    if (ConsoleUI::toUpper(session.role) != "ADMIN") {
        std::cout << ConsoleUI::RED << "  Access denied. ADMIN privileges required.\n"
                  << ConsoleUI::RESET;
        return;
    }

    ConsoleUI::printSubHeader("Advisor Credentials Lookup (ADMIN Special Access)");
    std::cout << ConsoleUI::YELLOW
              << "  [SECURITY] Re-enter your ADMIN password to view advisor passwords.\n"
              << ConsoleUI::RESET;

    std::string adminPwd = ConsoleUI::readPassword("  Admin Password : ");
    if (adminPwd.empty() && std::cin.eof()) return;

    UserSession verifySession;
    if (!db_.authenticateUser(session.username, adminPwd, verifySession) ||
        ConsoleUI::toUpper(verifySession.role) != "ADMIN") {
        std::cout << ConsoleUI::RED << "  Incorrect admin password. Access denied.\n"
                  << ConsoleUI::RESET;
        return;
    }

    const std::string sql =
        "SELECT user_id, username, full_name, password "
        "FROM users "
        "WHERE role = 'ADVISOR' "
        "ORDER BY user_id ASC";

    MysqlResult res = db_.query(sql);
    if (!res.valid()) {
        std::cout << ConsoleUI::RED << "  Query error: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
        return;
    }

    if (res.numRows() == 0) {
        std::cout << ConsoleUI::YELLOW << "  No ADVISOR accounts found.\n" << ConsoleUI::RESET;
        return;
    }

    std::cout << "\n" << ConsoleUI::BOLD
              << std::left
              << std::setw(6)  << "ID"
              << std::setw(18) << "Username"
              << std::setw(36) << "Full Name"
              << "Password"
              << ConsoleUI::RESET << "\n"
              << std::string(84, '-') << "\n";

    MYSQL_ROW row;
    int count = 0;
    while ((row = res.fetchRow()) != nullptr) {
        int id           = row[0] ? std::atoi(row[0]) : 0;
        std::string user = row[1] ? row[1] : "";
        std::string name = row[2] ? row[2] : "";
        std::string pwd  = row[3] ? row[3] : "";

        std::cout << std::left
                  << std::setw(6)  << id
                  << std::setw(18) << ConsoleUI::truncateText(user, 16)
                  << std::setw(36) << ConsoleUI::truncateText(name, 34)
                  << ConsoleUI::YELLOW << pwd << ConsoleUI::RESET << "\n";
        ++count;
    }
    std::cout << std::string(84, '-') << "\n"
              << "  Total advisor accounts: " << count << "\n";
}

/**
 * @brief Runs the Module 1.1 submenu, enforcing role-based access control (RBAC):
 *        ADVISORs see only option [1], while ADMINs see options [1]-[6].
 */
void UserManager::runMenu(const UserSession& session) {
    const bool isAdmin = (ConsoleUI::toUpper(session.role) == "ADMIN");

    while (true) {
        ConsoleUI::printHeader("USER ACCOUNT & SECURITY MANAGEMENT (" + session.role + ")");
        std::cout << "  [1] Change My Password\n";
        if (isAdmin) {
            std::cout << "  [2] View All User Accounts (Admin)\n"
                      << "  [3] Create New User Account (Admin)\n"
                      << "  [4] Reset User Password / Change Role (Admin)\n"
                      << "  [5] Delete User Account (Admin)\n"
                      << "  [6] View Advisor Passwords (Admin Special Access)\n";
        } else {
            std::cout << ConsoleUI::DIM
                      << "  [Note] User creation & role management are restricted to ADMIN accounts.\n"
                      << ConsoleUI::RESET;
        }
        std::cout << "  [0] Back to Main Menu\n";

        int maxOpt = isAdmin ? 6 : 1;
        int choice = ConsoleUI::readInt("\nSelect option [0-" + std::to_string(maxOpt) + "]: ", 0, maxOpt);
        if (choice == 0 || std::cin.eof()) {
            return;
        }

        switch (choice) {
            case 1: changeOwnPassword(session); break;
            case 2: if (isAdmin) listUsers(); break;
            case 3: if (isAdmin) createUser(); break;
            case 4: if (isAdmin) updateUser(session); break;
            case 5: if (isAdmin) deleteUser(session); break;
            case 6: if (isAdmin) viewAdvisorPasswords(session); break;
        }
        ConsoleUI::pauseScreen();
    }
}
