#ifndef USER_MANAGER_H
#define USER_MANAGER_H

/**
 * @file UserManager.h
 * @brief Declarations for Module 1.1: User Account & Security Management.
 */

#include "Database.h"
#include <optional>
#include <string>
#include <vector>

/**
 * @brief Public user account projection (excludes password for display/management).
 */
struct UserAccount {
    int userId = 0;         ///< Primary key (`users.user_id`)
    std::string username;   ///< Unique login username
    std::string fullName;   ///< Full display name
    std::string role;       ///< Role: "ADMIN" or "ADVISOR"
};

/**
 * @brief Module 1.1: User Account & Role Management.
 *
 * Supports self-service password changes for all logged-in users, plus
 * role-gated ADMIN account CRUD (list, create, update/reset password/role, delete)
 * with safeguards preventing deletion or demotion of the active or last ADMIN.
 */
class UserManager {
public:
    explicit UserManager(Database& db);

    /// Displays role-appropriate menu options and dispatches actions.
    void runMenu(const UserSession& session);

private:
    Database& db_;

    /// Allows the logged-in user to change their own password after verifying the current one.
    void changeOwnPassword(const UserSession& session);
    /// Admin-only: prints a table of all user accounts.
    void listUsers();
    /// Admin-only: creates a new ADVISOR or ADMIN account.
    void createUser();
    /// Admin-only: updates full name, role, or resets password for a chosen account.
    void updateUser(const UserSession& session);
    /// Admin-only: deletes a user account (guarded against self-delete and last-admin delete).
    void deleteUser(const UserSession& session);
    /// Admin-only (with password re-verification): displays advisor usernames and passwords.
    void viewAdvisorPasswords(const UserSession& session);

    /// Fetches all users ordered by `user_id ASC`.
    std::vector<UserAccount> fetchUsers();
    /// Finds a user by numeric `user_id` or case-insensitive `username`.
    std::optional<UserAccount> findUserByIdOrUsername(const std::string& key);
    /// Counts how many ADMIN accounts currently exist (used to preserve at least one admin).
    int countAdmins();
};

#endif // USER_MANAGER_H
