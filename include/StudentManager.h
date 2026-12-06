#ifndef STUDENT_MANAGER_H
#define STUDENT_MANAGER_H

/**
 * @file StudentManager.h
 * @brief Declarations for Module 2.0: Student & Academic Assessment Management (CRUD + Batch Import).
 */

#include "Database.h"
#include "RiskEngine.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

/**
 * @brief In-memory representation of a row from the `students` table.
 */
struct StudentRecord {
    int studentId = 0;               ///< Auto-increment primary key (`student_id`)
    std::string matricNo;            ///< Unique student matriculation number (e.g., B032410101)
    std::string fullName;            ///< Student's full name
    std::string course;              ///< Programme code (e.g., BAXI, BAXZ, BITP, BITS)
    double cgpa = 0.0;               ///< Cumulative Grade Point Average (0.00 - 4.00)
    double gpa = 0.0;                ///< Latest semester GPA (0.00 - 4.00)
    double labAssessment = 0.0;      ///< Lab assessment percentage (0.00 - 100.00)
    double continuousAssess = 0.0;   ///< Continuous assessment percentage (0.00 - 100.00)
    double riskScore = 0.0;          ///< Hybrid AI risk score (0.00 - 100.00)
    std::string riskLevel = "LOW";   ///< Risk tier: "LOW", "MEDIUM", or "HIGH"
    std::string recordType = "ACTIVE"; ///< "ACTIVE" (current cohort) or "HISTORICAL" (ML dataset)
    bool hasActualOutcome = false;   ///< True if `actual_outcome` is non-NULL (for HISTORICAL rows)
    int actualOutcome = 0;           ///< 0 = Safe/Passed, 1 = Failed/Probation
    int advisorId = 0;               ///< Foreign key (`students.advisor_id` -> `users.user_id`, 0 = Unassigned)
    std::string advisorName = "Unassigned"; ///< Joined from `users.full_name`
    std::string updatedAt;           ///< Last modification timestamp from MySQL
};

/**
 * @brief Lightweight advisor entry fetched from `users` for selection menus.
 */
struct AdvisorOption {
    int userId = 0;
    std::string username;
    std::string fullName;
};

/**
 * @brief Module 2.0: Student & Academic Assessment Management (CRUD).
 *
 * Handles creating, viewing/searching (including sorting & filtering by advisor),
 * updating, deleting, and batch-importing student records. Automatically evaluates
 * AI risk scores on add/update/import and invokes an optional intervention callback
 * when an ACTIVE student is flagged as MEDIUM or HIGH risk without an active case.
 */
class StudentManager {
public:
    /// Callback signature invoked when a flagged student needs an early intervention prompt.
    using InterventionPromptFn = std::function<void(const StudentRecord&)>;

    StudentManager(Database& db, RiskEngine& engine);

    /// Registers the callback used to create an intervention directly from StudentManager.
    void setInterventionCallback(InterventionPromptFn cb);
    /// Runs the Module 2.0 interactive submenu.
    void runMenu();

    /// 2.1 Creates a new ACTIVE or HISTORICAL student record and computes its AI risk score.
    void addStudent();
    /// 2.5 Parses a .txt/.csv file and performs a transactional batch insert/update into MySQL.
    void importStudentsFromFile();
    /// 2.2 Lists, sorts (by risk score or advisor), filters, or searches student records.
    void viewAndSearchStudents();
    /// 2.3 Updates a student's profile/marks/advisor and recalculates their AI risk score.
    void updateStudent();
    /// 2.4 Deletes a student record (cascade-deleting linked interventions).
    void deleteStudent();

    /// Looks up a single student by numeric `student_id` or case-insensitive `matric_no`.
    std::optional<StudentRecord> findByMatricOrId(const std::string& key);
    /// Queries students (left-joined with advisor info) with optional SQL WHERE and ORDER BY clauses.
    std::vector<StudentRecord> fetchStudents(const std::string& whereClause = "",
                                             const std::string& orderBy = "s.risk_score DESC, s.student_id ASC");

    /// Prints a formatted ASCII table of student records with color risk badges and advisor column.
    static void printStudentTable(const std::vector<StudentRecord>& rows);
    /// Prints a detailed single-student card, optionally including the d1..d5 AI breakdown.
    static void printStudentDetails(const StudentRecord& s, const RiskResult* breakdown = nullptr);

private:
    Database& db_;
    RiskEngine& engine_;
    InterventionPromptFn onCreateIntervention_;

    /// Fetches all ADVISOR accounts from `users` ordered alphabetically by full_name.
    std::vector<AdvisorOption> fetchAdvisors();
    /// Interactive prompt to choose an advisor by numbered menu (0 = Unassigned).
    int promptSelectAdvisor(int currentAdvisorId = 0, bool allowKeepCurrent = false,
                            std::string* outAdvisorName = nullptr,
                            const std::string& heading = "Assign Academic Advisor:");
    /// Interactive Active Cohort browser with live Sort, Tier/Advisor/Text Filters, and Inspect.
    void browseActiveStudents();

    /// Maps a 15-column joined MySQL row into a `StudentRecord` struct.
    StudentRecord mapRow(MYSQL_ROW row) const;
    /// Checks if an ACTIVE student is MEDIUM/HIGH risk with no active intervention and prompts to create one.
    void promptInterventionIfFlagged(const StudentRecord& s);
};

#endif // STUDENT_MANAGER_H
