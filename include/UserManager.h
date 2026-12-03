#ifndef USER_MANAGER_H
#define USER_MANAGER_H

#include "Database.h"
#include <optional>
#include <string>
#include <vector>

struct UserAccount {
    int userId = 0;
    std::string username;
    std::string fullName;
    std::string role;
};

/**
 * Module 1.1: User Account & Role Management.
 * Supports self-service password updates and Admin-only account CRUD.
 */
class UserManager {
public:
    explicit UserManager(Database& db);

    void runMenu(const UserSession& session);

private:
    Database& db_;

    void changeOwnPassword(const UserSession& session);
    void listUsers();
    void createUser();
    void updateUser(const UserSession& session);
    void deleteUser(const UserSession& session);

    std::vector<UserAccount> fetchUsers();
    std::optional<UserAccount> findUserByIdOrUsername(const std::string& key);
    int countAdmins();
};

#endif // USER_MANAGER_H
