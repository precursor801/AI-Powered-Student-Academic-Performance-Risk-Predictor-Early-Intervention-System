#ifndef INTERVENTION_MANAGER_H
#define INTERVENTION_MANAGER_H

#include "Database.h"
#include "StudentManager.h"
#include <optional>
#include <string>
#include <vector>

struct InterventionRecord {
    int interventionId = 0;
    int studentId = 0;
    std::string matricNo;
    std::string studentName;
    std::string course;
    double riskScore = 0.0;
    std::string riskLevel;
    std::string advisorName;
    std::string actionPlan;
    std::string counselingNotes;
    std::string status;
    std::string createdAt;
    std::string updatedAt;
};

/**
 * Module 4.0: Early Intervention & Counseling Tracking (CRUD).
 */
class InterventionManager {
public:
    InterventionManager(Database& db, StudentManager& studentMgr);

    void runMenu(const std::string& currentAdvisorName);

    void createIntervention(const std::string& currentAdvisorName);
    void createInterventionForStudent(const StudentRecord& student,
                                      const std::string& currentAdvisorName);
    void viewInterventions();
    void updateIntervention();
    void deleteIntervention();

private:
    Database& db_;
    StudentManager& studentMgr_;

    void insertInterventionPrompt(const StudentRecord& student,
                                  const std::string& currentAdvisorName);
    std::vector<InterventionRecord> fetchInterventions(const std::string& whereClause = "");
    std::optional<InterventionRecord> findById(int interventionId);
    static void printInterventionTable(const std::vector<InterventionRecord>& rows);
    static void printInterventionDetails(const InterventionRecord& r);
};

#endif // INTERVENTION_MANAGER_H
