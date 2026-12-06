/**
 * @file main.cpp
 * @brief Application entry point and main interactive menu controller (Module 1.0).
 *
 * This file wires together all subsystems of the AI-Powered Student Academic
 * Performance Risk Predictor & Early Intervention System:
 *   1. Enables ANSI terminal colors on Windows.
 *   2. Establishes a connection to the local XAMPP MySQL/MariaDB database.
 *   3. Authenticates the user (ADMIN or ADVISOR) against the `users` table.
 *   4. Instantiates all manager/engine classes using dependency injection.
 *   5. Connects StudentManager to InterventionManager via a callback so newly
 *      flagged MEDIUM/HIGH-risk students can immediately trigger an intervention.
 *   6. Runs the main menu event loop until the user logs out or closes stdin.
 */

#include "ConsoleUtils.h"
#include "Database.h"
#include "InterventionManager.h"
#include "ReportGenerator.h"
#include "RiskEngine.h"
#include "StudentManager.h"
#include "UserManager.h"

#include <iostream>
#include <string>

// An anonymous namespace limits the visibility of helper functions to this file only
// (equivalent to 'static' free functions in C), preventing linker symbol collisions.
namespace {

/**
 * @brief Attempts to connect to the MySQL/MariaDB server using default XAMPP settings,
 *        with an interactive retry prompt if the initial connection fails.
 *
 * @param db Reference to the Database wrapper object to connect.
 * @return true if a connection was established, false if the user declined to retry or EOF occurred.
 */
bool connectToDatabase(Database& db) {
    // Default XAMPP MySQL/MariaDB credentials for local development
    std::string host = "127.0.0.1";
    std::string user = "root";
    std::string pass = "";
    std::string name = "academic_risk_db";
    unsigned int port = 3306;

    std::cout << ConsoleUI::CYAN << "  Connecting to MySQL (" << host << ":" << port
              << ", db=" << name << ")...\n" << ConsoleUI::RESET;

    // Try automatic connection first so users don't have to type settings every launch
    if (db.connect(host, user, pass, name, port)) {
        std::cout << ConsoleUI::GREEN << "  [OK] Connected to MySQL database '"
                  << name << "'.\n" << ConsoleUI::RESET;
        return true;
    }

    // Print the underlying MySQL C API error message to aid troubleshooting
    std::cout << ConsoleUI::RED << "\n  [ERROR] Could not connect to MySQL: "
              << db.lastError() << "\n" << ConsoleUI::RESET
              << "  Ensure XAMPP MySQL is running on 127.0.0.1:3306 and schema.sql has been imported.\n";

    // Allow the user to enter custom host/port/user/password/db values in a retry loop
    while (!std::cin.eof()) {
        if (!ConsoleUI::confirmAction("  Would you like to retry or enter custom MySQL connection settings?")) {
            return false;
        }

        // Passing allowEmpty=true lets the user press [Enter] to keep the bracketed default
        std::string inHost = ConsoleUI::readLine("  Host [" + host + "]: ", true);
        if (!inHost.empty()) host = inHost;

        std::string inPort = ConsoleUI::readLine("  Port [" + std::to_string(port) + "]: ", true);
        if (!inPort.empty()) {
            try {
                // Convert string to unsigned long and cast to unsigned int for port number
                port = static_cast<unsigned int>(std::stoul(inPort));
            } catch (...) {
                // If user typed non-numeric port text, keep the previous valid port
                std::cout << ConsoleUI::YELLOW << "  Keeping port " << port << ".\n" << ConsoleUI::RESET;
            }
        }

        std::string inUser = ConsoleUI::readLine("  Username [" + user + "]: ", true);
        if (!inUser.empty()) user = inUser;

        // Password may legitimately be empty (as in default XAMPP root)
        pass = ConsoleUI::readLine("  Password (press Enter for empty): ", true);

        std::string inName = ConsoleUI::readLine("  Database [" + name + "]: ", true);
        if (!inName.empty()) name = inName;

        if (db.connect(host, user, pass, name, port)) {
            std::cout << ConsoleUI::GREEN << "  [OK] Connected to MySQL database '"
                      << name << "'.\n" << ConsoleUI::RESET;
            return true;
        }
        std::cout << ConsoleUI::RED << "  Connection failed: " << db.lastError()
                  << "\n" << ConsoleUI::RESET;
    }
    return false;
}

/**
 * @brief Prompts the user for username and masked password up to 3 attempts.
 *
 * @param db      Connected Database instance used to verify credentials.
 * @param session Output struct populated with userId, username, fullName, and role on success.
 * @return true if authentication succeeded, false after 3 failed attempts or EOF.
 */
bool performLogin(Database& db, UserSession& session) {
    ConsoleUI::printSubHeader("SYSTEM AUTHENTICATION (Academic Advisor / Admin Login)");
    constexpr int MAX_ATTEMPTS = 3;

    for (int attempt = 1; attempt <= MAX_ATTEMPTS; ++attempt) {
        std::string username = ConsoleUI::readLine("  Username: ");
        if (username.empty() && std::cin.eof()) return false;

        // readPassword masks typed characters with '*' on interactive Windows consoles
        std::string password = ConsoleUI::readPassword("  Password: ");
        if (password.empty() && std::cin.eof()) return false;

        if (db.authenticateUser(username, password, session)) {
            std::cout << ConsoleUI::GREEN << "\n  [OK] Login successful! Welcome, "
                      << session.fullName << " (" << session.role << ").\n"
                      << ConsoleUI::RESET;
            return true;
        }

        std::cout << ConsoleUI::RED << "  Invalid username or password ("
                  << attempt << "/" << MAX_ATTEMPTS << ").\n" << ConsoleUI::RESET;
    }

    std::cout << ConsoleUI::RED << "\n  Maximum login attempts exceeded. Exiting.\n"
              << ConsoleUI::RESET;
    return false;
}

} // namespace

/**
 * @brief Program entry point. Initializes UI, DB, login session, modules, and menu loop.
 */
int main() {
    // Enable ANSI escape codes (colors, bold, etc.) on Windows Command Prompt / PowerShell
    ConsoleUI::enableAnsiConsole();

    ConsoleUI::printHeader(
        "AI-POWERED STUDENT ACADEMIC PERFORMANCE RISK PREDICTOR & EARLY INTERVENTION SYSTEM\n"
        "  Course: BAXU 2913 - Workshop 1 | UTeM FAICS");

    // Step 1: Connect to MySQL (Database destructor will automatically disconnect on exit)
    Database db;
    if (!connectToDatabase(db)) {
        return 1;
    }
    // Ensure newer schema columns (such as `students.advisor_id`) exist on older DBs
    if (!db.ensureSchemaUpdates()) {
        std::cout << ConsoleUI::YELLOW
                  << "  [WARN] Schema check warning: " << db.lastError() << "\n"
                  << ConsoleUI::RESET;
    }

    // Step 2: Authenticate user and load their UserSession (ID, full name, role)
    UserSession session;
    if (!performLogin(db, session)) {
        return 1;
    }

    // Step 3: Instantiate all application modules, passing shared dependencies by reference
    RiskEngine riskEngine(db);
    StudentManager studentManager(db, riskEngine);
    InterventionManager interventionManager(db, studentManager);
    ReportGenerator reportGenerator(db);
    UserManager userManager(db);

    // Step 4: Register a lambda callback on StudentManager.
    // Why a callback? It decouples StudentManager from having to directly include/depend on
    // InterventionManager, avoiding a circular header dependency (InterventionManager already
    // depends on StudentManager). When a student is added/updated with HIGH or MEDIUM risk,
    // StudentManager invokes this lambda to launch the intervention creation prompt.
    studentManager.setInterventionCallback([&](const StudentRecord& flaggedStudent) {
        interventionManager.createInterventionForStudent(flaggedStudent, session.fullName);
    });

    // Step 5: Main interactive menu loop
    while (true) {
        ConsoleUI::printHeader(
            "MAIN SYSTEM MENU (1.0) | User: " + session.fullName + " [" + session.role + "]");
        std::cout << "  [1] Student & Academic Assessment Management (Module 2.0 - CRUD)\n"
                  << "  [2] AI Risk Engine & Parameter Management    (Module 3.0 - ML + CRUD)\n"
                  << "  [3] Early Intervention & Counseling Tracking (Module 4.0 - CRUD)\n"
                  << "  [4] Analytical Reports & CSV Export          (Module 5.0)\n"
                  << "  [5] Quick Cohort Risk Dashboard\n"
                  << "  [6] User Account & Security Management       ("
                  // Show role-appropriate label for option [6]
                  << (ConsoleUI::toUpper(session.role) == "ADMIN" ? "Admin Tools + Password"
                                                                  : "Change My Password")
                  << ")\n"
                  << "  [0] Logout & Exit\n";

        int choice = ConsoleUI::readInt("\nSelect module [0-6]: ", 0, 6);
        if (choice == 0 || std::cin.eof()) {
            std::cout << ConsoleUI::CYAN << "\n  Session closed. Goodbye!\n" << ConsoleUI::RESET;
            break;
        }

        // Dispatch to the selected module's submenu
        switch (choice) {
            case 1: studentManager.runMenu(); break;
            case 2: riskEngine.runParameterMenu(); break;
            case 3: interventionManager.runMenu(session.fullName); break;
            case 4: reportGenerator.runMenu(); break;
            case 5:
                // Shortcut directly to the Cohort Summary & ASCII charts without entering Module 5 menu
                reportGenerator.displayCohortSummaryAndCharts();
                ConsoleUI::pauseScreen();
                break;
            case 6: userManager.runMenu(session); break;
        }
    }

    return 0;
}
