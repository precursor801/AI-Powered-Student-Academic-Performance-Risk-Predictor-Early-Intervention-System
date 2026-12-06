/**
 * @file InterventionManager.cpp
 * @brief Implementation of Module 4.0: Early Intervention & Counseling Tracking (CRUD).
 *
 * Manages records in the `interventions` table, always joining with `students` so advisors
 * see the student's Matric No, Name, Programme, and live Risk Score alongside each case.
 * Supports:
 *   - 4.1 Create Intervention (standalone or triggered via StudentManager callback)
 *   - 4.2 View / Filter Interventions (All, by Status, or Unaddressed At-Risk Students)
 *   - 4.3 Update Status, Action Plan, and Counseling Notes
 *   - 4.4 Delete / Archive Intervention Case
 */

#include "InterventionManager.h"
#include "ConsoleUtils.h"

#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>

InterventionManager::InterventionManager(Database& db, StudentManager& studentMgr)
    : db_(db), studentMgr_(studentMgr) {}

/**
 * @brief Executes an INNER JOIN query between `interventions` and `students`.
 *
 * Results are ordered using MySQL's `FIELD()` function so unresolved cases appear first:
 *   OPEN -> IN_PROGRESS -> RESOLVED, then highest risk score first.
 */
std::vector<InterventionRecord> InterventionManager::fetchInterventions(const std::string& whereClause) {
    std::vector<InterventionRecord> rows;
    std::ostringstream sql;
    sql << "SELECT i.intervention_id, i.student_id, s.matric_no, s.full_name, s.course, "
           "s.risk_score, s.risk_level, i.advisor_name, i.action_plan, "
           "COALESCE(i.counseling_notes, ''), i.status, i.created_at, i.updated_at "
           "FROM interventions i "
           "INNER JOIN students s ON i.student_id = s.student_id ";
    if (!whereClause.empty()) {
        sql << "WHERE " << whereClause << " ";
    }
    sql << "ORDER BY FIELD(i.status, 'OPEN', 'IN_PROGRESS', 'RESOLVED'), "
           "s.risk_score DESC, i.intervention_id DESC";

    MysqlResult res = db_.query(sql.str());
    if (!res.valid()) {
        std::cout << ConsoleUI::RED << "  Query error: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
        return rows;
    }

    MYSQL_ROW row;
    while ((row = res.fetchRow()) != nullptr) {
        InterventionRecord r;
        r.interventionId  = row[0]  ? std::atoi(row[0]) : 0;
        r.studentId       = row[1]  ? std::atoi(row[1]) : 0;
        r.matricNo        = row[2]  ? row[2] : "";
        r.studentName     = row[3]  ? row[3] : "";
        r.course          = row[4]  ? row[4] : "";
        r.riskScore       = row[5]  ? std::atof(row[5]) : 0.0;
        r.riskLevel       = row[6]  ? row[6] : "LOW";
        r.advisorName     = row[7]  ? row[7] : "";
        r.actionPlan      = row[8]  ? row[8] : "";
        r.counselingNotes = row[9]  ? row[9] : "";
        r.status          = row[10] ? row[10] : "OPEN";
        r.createdAt       = row[11] ? row[11] : "";
        r.updatedAt       = row[12] ? row[12] : "";
        rows.push_back(r);
    }
    return rows;
}

/**
 * @brief Looks up a single intervention case by its primary key `intervention_id`.
 */
std::optional<InterventionRecord> InterventionManager::findById(int interventionId) {
    auto rows = fetchInterventions("i.intervention_id = " + std::to_string(interventionId));
    if (rows.empty()) {
        return std::nullopt;
    }
    return rows.front();
}

/**
 * @brief Displays a formatted summary table of intervention cases with ANSI risk & status badges.
 */
void InterventionManager::printInterventionTable(const std::vector<InterventionRecord>& rows) {
    if (rows.empty()) {
        std::cout << ConsoleUI::YELLOW << "  No intervention records found.\n"
                  << ConsoleUI::RESET;
        return;
    }

    std::cout << "\n" << ConsoleUI::BOLD
              << std::left
              << std::setw(5)  << "ID"
              << std::setw(12) << "Matric"
              << std::setw(24) << "Student Name"
              << std::setw(14) << "Risk"
              << std::setw(15) << "Status"
              << std::setw(22) << "Advisor"
              << "Action Plan"
              << ConsoleUI::RESET << "\n"
              << std::string(118, '-') << "\n";

    for (const auto& r : rows) {
        std::cout << std::left
                  << std::setw(5)  << r.interventionId
                  << std::setw(12) << r.matricNo
                  << std::setw(24) << ConsoleUI::truncateText(r.studentName, 22)
                  << ConsoleUI::riskBadge(r.riskLevel);

        // Compensate for invisible ANSI color escape characters in `riskBadge`
        std::size_t riskLen = (r.riskLevel == "MEDIUM") ? 13 :
                              (r.riskLevel == "HIGH")   ? 11 : 10;
        if (riskLen < 14) {
            std::cout << std::string(14 - riskLen, ' ');
        }

        // Compensate for invisible ANSI escape characters in `statusBadge` ("[<STATUS>]" = len + 2)
        std::cout << ConsoleUI::statusBadge(r.status);
        std::size_t statusLen = r.status.size() + 2;
        if (statusLen < 15) {
            std::cout << std::string(15 - statusLen, ' ');
        }

        std::cout << std::setw(22) << ConsoleUI::truncateText(r.advisorName, 20)
                  << ConsoleUI::truncateText(r.actionPlan, 26) << "\n";
    }
    std::cout << std::string(118, '-') << "\n"
              << "  Total cases: " << rows.size() << "\n";
}

/**
 * @brief Prints full details for a single intervention case, including counseling notes and timestamps.
 */
void InterventionManager::printInterventionDetails(const InterventionRecord& r) {
    ConsoleUI::printSubHeader("Intervention Case #" + std::to_string(r.interventionId));
    std::cout << std::fixed << std::setprecision(2)
              << "  Student          : " << r.matricNo << " - " << r.studentName
              << " (" << r.course << ")\n"
              << "  Current Risk     : " << r.riskScore << "/100  "
              << ConsoleUI::riskBadge(r.riskLevel) << "\n"
              << "  Case Status      : " << ConsoleUI::statusBadge(r.status) << "\n"
              << "  Advisor          : " << r.advisorName << "\n"
              << "  Action Plan      : " << r.actionPlan << "\n"
              << "  Counseling Notes : " << (r.counselingNotes.empty() ? "(none)" : r.counselingNotes) << "\n"
              << "  Created / Updated: " << r.createdAt << " / " << r.updatedAt << "\n";
}

/**
 * @brief Shared prompt helper that collects advisor name (defaulting to the logged-in user),
 *        action plan, optional counseling notes, and initial status, then inserts into MySQL.
 */
void InterventionManager::insertInterventionPrompt(const StudentRecord& student,
                                                   const std::string& currentAdvisorName) {
    std::string advisor = ConsoleUI::readLine(
        "  Advisor Name [" + currentAdvisorName + "]: ", true);
    if (advisor.empty()) {
        advisor = currentAdvisorName;
    }

    std::string actionPlan = ConsoleUI::readLine("  Action Plan (max 255 chars): ");
    if (actionPlan.empty() && std::cin.eof()) return;
    if (actionPlan.size() > 255) {
        actionPlan = actionPlan.substr(0, 255); // Enforce VARCHAR(255) column limit
    }
    std::string notes = ConsoleUI::readLine("  Counseling Notes (optional): ", true);

    std::cout << "  Initial Status: [1] OPEN   [2] IN_PROGRESS\n";
    int st = ConsoleUI::readInt("  Select status [1-2]: ", 1, 2);
    std::string status = (st == 2) ? "IN_PROGRESS" : "OPEN";

    std::ostringstream sql;
    sql << "INSERT INTO interventions (student_id, advisor_name, action_plan, counseling_notes, status) VALUES ("
        << student.studentId << ", '"
        << db_.escapeString(advisor) << "', '"
        << db_.escapeString(actionPlan) << "', '"
        << db_.escapeString(notes) << "', '"
        << status << "')";

    if (!db_.execute(sql.str())) {
        std::cout << ConsoleUI::RED << "  Failed to create intervention: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
        return;
    }

    std::cout << ConsoleUI::GREEN << "\n  [OK] Intervention Case #" << db_.lastInsertId()
              << " created for " << student.matricNo << " (" << student.fullName << ").\n"
              << ConsoleUI::RESET;
}

/**
 * @brief Callback entry point invoked by StudentManager when an added/updated student
 *        is flagged as HIGH or MEDIUM risk.
 */
void InterventionManager::createInterventionForStudent(const StudentRecord& student,
                                                       const std::string& currentAdvisorName) {
    ConsoleUI::printSubHeader("Create Early Intervention Case for " + student.matricNo);
    std::cout << "  Student          : " << student.fullName << " (" << student.course << ")  "
              << ConsoleUI::riskBadge(student.riskLevel) << "\n"
              << "  Assigned Advisor : " << student.advisorName << "\n\n";
    insertInterventionPrompt(student, currentAdvisorName);
}

/**
 * @brief 4.1 Create: Lists flagged ACTIVE students first for advisor convenience,
 *        then prompts for a Student ID or Matric No and creates an intervention case.
 */
void InterventionManager::createIntervention(const std::string& currentAdvisorName) {
    ConsoleUI::printSubHeader("4.1 Create Counseling / Intervention Case");

    auto flagged = studentMgr_.fetchStudents(
        "record_type = 'ACTIVE' AND risk_level IN ('HIGH', 'MEDIUM')");
    if (!flagged.empty()) {
        std::cout << "  Flagged At-Risk Active Students (HIGH / MEDIUM):\n";
        StudentManager::printStudentTable(flagged);
    }

    std::string key = ConsoleUI::readLine("\n  Enter Student ID or Matric No: ");
    auto opt = studentMgr_.findByMatricOrId(key);
    if (!opt.has_value()) {
        std::cout << ConsoleUI::RED << "  Student '" << key << "' not found.\n"
                  << ConsoleUI::RESET;
        return;
    }

    insertInterventionPrompt(*opt, currentAdvisorName);
}

/**
 * @brief 4.2 Read: Offers three views:
 *   [1] All cases (with optional drill-down into full counseling notes by Case ID)
 *   [2] Filtered by status (`OPEN`, `IN_PROGRESS`, or `RESOLVED`)
 *   [3] Gap analysis: HIGH/MEDIUM-risk ACTIVE students who do NOT yet have an active case
 */
void InterventionManager::viewInterventions() {
    ConsoleUI::printSubHeader("4.2 View Active & Flagged Intervention Cases");
    std::cout << "  [1] View All Intervention Cases\n"
              << "  [2] Filter by Status (OPEN / IN_PROGRESS / RESOLVED)\n"
              << "  [3] View Flagged Students Without Active (OPEN/IN_PROGRESS) Intervention\n"
              << "  [0] Back\n";

    int choice = ConsoleUI::readInt("\nSelect view option [0-3]: ", 0, 3);
    if (choice == 0 || std::cin.eof()) return;

    if (choice == 1) {
        auto rows = fetchInterventions();
        printInterventionTable(rows);
        if (!rows.empty() && ConsoleUI::confirmAction("  Inspect detailed notes for a specific Case ID?")) {
            int id = ConsoleUI::readInt("  Enter Intervention ID: ", 1, 1000000);
            auto item = findById(id);
            if (item.has_value()) {
                printInterventionDetails(*item);
            } else {
                std::cout << ConsoleUI::RED << "  Case #" << id << " not found.\n" << ConsoleUI::RESET;
            }
        }
    } else if (choice == 2) {
        std::cout << "  [1] OPEN   [2] IN_PROGRESS   [3] RESOLVED\n";
        int st = ConsoleUI::readInt("  Choose status [1-3]: ", 1, 3);
        std::string statusStr = (st == 1) ? "OPEN" : (st == 2) ? "IN_PROGRESS" : "RESOLVED";
        printInterventionTable(fetchInterventions("i.status = '" + statusStr + "'"));
    } else if (choice == 3) {
        // Subquery finds students with no OPEN or IN_PROGRESS intervention (RESOLVED doesn't count as active)
        auto unaddressed = studentMgr_.fetchStudents(
            "record_type = 'ACTIVE' AND risk_level IN ('HIGH', 'MEDIUM') "
            "AND student_id NOT IN ("
            "  SELECT DISTINCT student_id FROM interventions WHERE status IN ('OPEN', 'IN_PROGRESS')"
            ")");
        std::cout << "\n  Flagged Students Requiring New Intervention:\n";
        StudentManager::printStudentTable(unaddressed);
    }
}

/**
 * @brief 4.3 Update: Lets an advisor advance case status (e.g., OPEN -> IN_PROGRESS -> RESOLVED),
 *        revise the action plan, or update counseling notes (pressing Enter keeps existing values).
 */
void InterventionManager::updateIntervention() {
    ConsoleUI::printSubHeader("4.3 Update Intervention Status & Advisor Notes");
    printInterventionTable(fetchInterventions());

    int id = ConsoleUI::readInt("\n  Enter Intervention ID to update (0 to cancel): ", 0, 1000000);
    if (id == 0) return;

    auto opt = findById(id);
    if (!opt.has_value()) {
        std::cout << ConsoleUI::RED << "  Intervention Case #" << id << " not found.\n"
                  << ConsoleUI::RESET;
        return;
    }

    InterventionRecord r = *opt;
    printInterventionDetails(r);

    std::cout << "\n  Update Status: [1] OPEN   [2] IN_PROGRESS   [3] RESOLVED   [4] Keep Current ("
              << r.status << ")\n";
    int st = ConsoleUI::readInt("  Select option [1-4]: ", 1, 4);
    if (st == 1) r.status = "OPEN";
    else if (st == 2) r.status = "IN_PROGRESS";
    else if (st == 3) r.status = "RESOLVED";

    std::string newPlan = ConsoleUI::readLine("  New Action Plan (Enter to keep current): ", true);
    if (!newPlan.empty()) {
        r.actionPlan = (newPlan.size() > 255) ? newPlan.substr(0, 255) : newPlan;
    }

    std::string newNotes = ConsoleUI::readLine("  New Counseling Notes (Enter to keep current): ", true);
    if (!newNotes.empty()) {
        r.counselingNotes = newNotes;
    }

    std::ostringstream sql;
    sql << "UPDATE interventions SET "
        << "status = '" << db_.escapeString(r.status) << "', "
        << "action_plan = '" << db_.escapeString(r.actionPlan) << "', "
        << "counseling_notes = '" << db_.escapeString(r.counselingNotes) << "' "
        << "WHERE intervention_id = " << r.interventionId;

    if (db_.execute(sql.str())) {
        std::cout << ConsoleUI::GREEN << "\n  [OK] Intervention Case #" << r.interventionId
                  << " updated successfully.\n" << ConsoleUI::RESET;
    } else {
        std::cout << ConsoleUI::RED << "  Update failed: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
    }
}

/**
 * @brief 4.4 Delete: Permanently deletes an intervention record after displaying details and confirming.
 */
void InterventionManager::deleteIntervention() {
    ConsoleUI::printSubHeader("4.4 Delete / Archive Intervention Case");
    printInterventionTable(fetchInterventions());

    int id = ConsoleUI::readInt("\n  Enter Intervention ID to delete (0 to cancel): ", 0, 1000000);
    if (id == 0) return;

    auto opt = findById(id);
    if (!opt.has_value()) {
        std::cout << ConsoleUI::RED << "  Intervention Case #" << id << " not found.\n"
                  << ConsoleUI::RESET;
        return;
    }

    printInterventionDetails(*opt);
    if (!ConsoleUI::confirmAction("  Confirm deletion of Intervention Case #" + std::to_string(id) + "?")) {
        std::cout << "  Deletion cancelled.\n";
        return;
    }

    if (db_.execute("DELETE FROM interventions WHERE intervention_id = " + std::to_string(id))) {
        std::cout << ConsoleUI::GREEN << "  [OK] Intervention Case #" << id
                  << " deleted.\n" << ConsoleUI::RESET;
    } else {
        std::cout << ConsoleUI::RED << "  Delete failed: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
    }
}

/**
 * @brief Runs the interactive Module 4.0 submenu loop.
 */
void InterventionManager::runMenu(const std::string& currentAdvisorName) {
    while (true) {
        ConsoleUI::printHeader("MODULE 4.0 - EARLY INTERVENTION & COUNSELING TRACKING");
        std::cout << "  [1] Create Counseling / Intervention Case (Create)\n"
                  << "  [2] View Active & Flagged Student Cases (Read)\n"
                  << "  [3] Update Case Status & Advisor Notes (Update)\n"
                  << "  [4] Delete / Archive Intervention Case (Delete)\n"
                  << "  [0] Back to Main Menu\n";

        int choice = ConsoleUI::readInt("\nSelect option [0-4]: ", 0, 4);
        if (choice == 0 || std::cin.eof()) {
            return;
        }

        switch (choice) {
            case 1: createIntervention(currentAdvisorName); break;
            case 2: viewInterventions(); break;
            case 3: updateIntervention(); break;
            case 4: deleteIntervention(); break;
        }
        ConsoleUI::pauseScreen();
    }
}
