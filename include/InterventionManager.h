#ifndef INTERVENTION_MANAGER_H
#define INTERVENTION_MANAGER_H

/**
 * @file InterventionManager.h
 * @brief Declarations for Module 4.0: Early Intervention & Counseling Tracking (CRUD).
 */

#include "Database.h"
#include "StudentManager.h"
#include <optional>
#include <string>
#include <vector>

/**
 * @brief Joined view of an `interventions` row combined with the linked student's profile.
 */
struct InterventionRecord {
    int interventionId = 0;        ///< Primary key (`interventions.intervention_id`)
    int studentId = 0;             ///< Foreign key (`students.student_id`)
    std::string matricNo;          ///< Joined from `students.matric_no`
    std::string studentName;       ///< Joined from `students.full_name`
    std::string course;            ///< Joined from `students.course`
    double riskScore = 0.0;        ///< Joined from `students.risk_score`
    std::string riskLevel;         ///< Joined from `students.risk_level`
    std::string advisorName;       ///< Academic advisor handling the intervention
    std::string actionPlan;        ///< Planned remedial action (up to 255 chars)
    std::string counselingNotes;   ///< Detailed counseling session notes
    std::string status;            ///< Case status: "OPEN", "IN_PROGRESS", or "RESOLVED"
    std::string createdAt;         ///< Creation timestamp
    std::string updatedAt;         ///< Last update timestamp
};

/**
 * @brief Module 4.0: Early Intervention & Counseling Tracking (CRUD).
 *
 * Enables advisors to log, view, filter, update, and delete counseling cases
 * linked via foreign key to flagged students.
 */
class InterventionManager {
public:
    InterventionManager(Database& db, StudentManager& studentMgr);

    /// Runs the Module 4.0 interactive submenu.
    void runMenu(const std::string& currentAdvisorName);

    /// 4.1 Prompts for a student (showing flagged students first) and creates an intervention case.
    void createIntervention(const std::string& currentAdvisorName);
    /// Direct entry point invoked via callback when StudentManager flags an at-risk student.
    void createInterventionForStudent(const StudentRecord& student,
                                      const std::string& currentAdvisorName);
    /// 4.2 Views all cases, filters by status, or lists flagged students lacking active interventions.
    void viewInterventions();
    /// 4.3 Updates an existing intervention's status, action plan, or counseling notes.
    void updateIntervention();
    /// 4.4 Permanently deletes an intervention case after confirmation.
    void deleteIntervention();

private:
    Database& db_;
    StudentManager& studentMgr_;

    /// Shared helper that collects advisor/plan/notes/status and executes the INSERT query.
    void insertInterventionPrompt(const StudentRecord& student,
                                  const std::string& currentAdvisorName);
    /// Fetches joined intervention + student records ordered by status priority and risk score.
    std::vector<InterventionRecord> fetchInterventions(const std::string& whereClause = "");
    /// Looks up a single intervention case by its primary key.
    std::optional<InterventionRecord> findById(int interventionId);
    /// Prints a formatted summary table of intervention cases.
    static void printInterventionTable(const std::vector<InterventionRecord>& rows);
    /// Prints full details (including counseling notes and timestamps) for one case.
    static void printInterventionDetails(const InterventionRecord& r);
};

#endif // INTERVENTION_MANAGER_H
