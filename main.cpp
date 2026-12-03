#include "ConsoleUtils.h"
#include "Database.h"
#include "InterventionManager.h"
#include "ReportGenerator.h"
#include "RiskEngine.h"
#include "StudentManager.h"
#include "UserManager.h"

#include <iostream>
#include <string>

namespace {

bool connectToDatabase(Database& db) {
    std::string host = "127.0.0.1";
    std::string user = "root";
    std::string pass = "";
    std::string name = "academic_risk_db";
    unsigned int port = 3306;

    std::cout << ConsoleUI::CYAN << "  Connecting to MySQL (" << host << ":" << port
              << ", db=" << name << ")...\n" << ConsoleUI::RESET;

    if (db.connect(host, user, pass, name, port)) {
        std::cout << ConsoleUI::GREEN << "  [OK] Connected to MySQL database '"
                  << name << "'.\n" << ConsoleUI::RESET;
        return true;
    }

    std::cout << ConsoleUI::RED << "\n  [ERROR] Could not connect to MySQL: "
              << db.lastError() << "\n" << ConsoleUI::RESET
              << "  Ensure XAMPP MySQL is running on 127.0.0.1:3306 and schema.sql has been imported.\n";

    while (!std::cin.eof()) {
        if (!ConsoleUI::confirmAction("  Would you like to retry or enter custom MySQL connection settings?")) {
            return false;
        }
        std::string inHost = ConsoleUI::readLine("  Host [" + host + "]: ", true);
        if (!inHost.empty()) host = inHost;

        std::string inPort = ConsoleUI::readLine("  Port [" + std::to_string(port) + "]: ", true);
        if (!inPort.empty()) {
            try {
                port = static_cast<unsigned int>(std::stoul(inPort));
            } catch (...) {
                std::cout << ConsoleUI::YELLOW << "  Keeping port " << port << ".\n" << ConsoleUI::RESET;
            }
        }

        std::string inUser = ConsoleUI::readLine("  Username [" + user + "]: ", true);
        if (!inUser.empty()) user = inUser;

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

bool performLogin(Database& db, UserSession& session) {
    ConsoleUI::printSubHeader("SYSTEM AUTHENTICATION (Academic Advisor / Admin Login)");
    constexpr int MAX_ATTEMPTS = 3;

    for (int attempt = 1; attempt <= MAX_ATTEMPTS; ++attempt) {
        std::string username = ConsoleUI::readLine("  Username: ");
        if (username.empty() && std::cin.eof()) return false;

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

int main() {
    ConsoleUI::enableAnsiConsole();

    ConsoleUI::printHeader(
        "AI-POWERED STUDENT ACADEMIC PERFORMANCE RISK PREDICTOR & EARLY INTERVENTION SYSTEM\n"
        "  Course: BAXU 2913 - Workshop 1 | UTeM FAICS");

    Database db;
    if (!connectToDatabase(db)) {
        return 1;
    }

    UserSession session;
    if (!performLogin(db, session)) {
        return 1;
    }

    RiskEngine riskEngine(db);
    StudentManager studentManager(db, riskEngine);
    InterventionManager interventionManager(db, studentManager);
    ReportGenerator reportGenerator(db);
    UserManager userManager(db);

    studentManager.setInterventionCallback([&](const StudentRecord& flaggedStudent) {
        interventionManager.createInterventionForStudent(flaggedStudent, session.fullName);
    });

    while (true) {
        ConsoleUI::printHeader(
            "MAIN SYSTEM MENU (1.0) | User: " + session.fullName + " [" + session.role + "]");
        std::cout << "  [1] Student & Academic Assessment Management (Module 2.0 - CRUD)\n"
                  << "  [2] AI Risk Engine & Parameter Management    (Module 3.0 - ML + CRUD)\n"
                  << "  [3] Early Intervention & Counseling Tracking (Module 4.0 - CRUD)\n"
                  << "  [4] Analytical Reports & CSV Export          (Module 5.0)\n"
                  << "  [5] Quick Cohort Risk Dashboard\n"
                  << "  [6] User Account & Security Management       ("
                  << (ConsoleUI::toUpper(session.role) == "ADMIN" ? "Admin Tools + Password"
                                                                  : "Change My Password")
                  << ")\n"
                  << "  [0] Logout & Exit\n";

        int choice = ConsoleUI::readInt("\nSelect module [0-6]: ", 0, 6);
        if (choice == 0 || std::cin.eof()) {
            std::cout << ConsoleUI::CYAN << "\n  Session closed. Goodbye!\n" << ConsoleUI::RESET;
            break;
        }

        switch (choice) {
            case 1: studentManager.runMenu(); break;
            case 2: riskEngine.runParameterMenu(); break;
            case 3: interventionManager.runMenu(session.fullName); break;
            case 4: reportGenerator.runMenu(); break;
            case 5:
                reportGenerator.displayCohortSummaryAndCharts();
                ConsoleUI::pauseScreen();
                break;
            case 6: userManager.runMenu(session); break;
        }
    }

    return 0;
}
