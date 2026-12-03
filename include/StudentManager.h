#ifndef STUDENT_MANAGER_H
#define STUDENT_MANAGER_H

#include "Database.h"
#include "RiskEngine.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

struct StudentRecord {
    int studentId = 0;
    std::string matricNo;
    std::string fullName;
    std::string course;
    double cgpa = 0.0;
    double gpa = 0.0;
    double labAssessment = 0.0;
    double continuousAssess = 0.0;
    double riskScore = 0.0;
    std::string riskLevel = "LOW";
    std::string recordType = "ACTIVE";
    bool hasActualOutcome = false;
    int actualOutcome = 0;
    std::string updatedAt;
};

/**
 * Module 2.0: Student & Academic Assessment Management (CRUD).
 */
class StudentManager {
public:
    using InterventionPromptFn = std::function<void(const StudentRecord&)>;

    StudentManager(Database& db, RiskEngine& engine);

    void setInterventionCallback(InterventionPromptFn cb);
    void runMenu();

    void addStudent();
    void importStudentsFromFile();
    void viewAndSearchStudents();
    void updateStudent();
    void deleteStudent();

    std::optional<StudentRecord> findByMatricOrId(const std::string& key);
    std::vector<StudentRecord> fetchStudents(const std::string& whereClause = "",
                                             const std::string& orderBy = "risk_score DESC, student_id ASC");

    static void printStudentTable(const std::vector<StudentRecord>& rows);
    static void printStudentDetails(const StudentRecord& s, const RiskResult* breakdown = nullptr);

private:
    Database& db_;
    RiskEngine& engine_;
    InterventionPromptFn onCreateIntervention_;

    StudentRecord mapRow(MYSQL_ROW row) const;
    void promptInterventionIfFlagged(const StudentRecord& s);
};

#endif // STUDENT_MANAGER_H
