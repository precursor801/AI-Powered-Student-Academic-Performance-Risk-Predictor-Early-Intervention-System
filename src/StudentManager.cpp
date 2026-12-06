/**
 * @file StudentManager.cpp
 * @brief Implementation of Module 2.0: Student & Academic Assessment Management (CRUD + Batch Import).
 *
 * Manages the `students` table in MySQL and integrates directly with `RiskEngine`:
 *   - 2.1 Add Student (`addStudent`): Validates inputs, computes hybrid AI risk score,
 *         inserts into MySQL, and offers immediate intervention creation if MEDIUM/HIGH risk.
 *   - 2.2 View / Search (`viewAndSearchStudents`): Lists ACTIVE cohort, filters by risk tier,
 *         searches by matric/name, or views HISTORICAL ML training records.
 *   - 2.3 Update Student (`updateStudent`): Allows partial updates (Enter to keep current value),
 *         recalculates AI risk score, and checks if an intervention should be triggered.
 *   - 2.4 Delete Student (`deleteStudent`): Confirms and deletes (cascade-deleting interventions).
 *   - 2.5 Batch Import (`importStudentsFromFile`): Parses `.txt`/`.csv` files supporting comma,
 *         pipe, semicolon, and tab delimiters, handles UTF-8 BOM, validates each row, previews
 *         parsed data, lets user Skip or Update duplicates, and wraps DB writes in an atomic
 *         MySQL transaction (`START TRANSACTION` / `COMMIT` / `ROLLBACK`).
 */

#include "StudentManager.h"
#include "ConsoleUtils.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <unordered_set>

// Internal helper functions scoped exclusively to this translation unit
namespace {

/**
 * @brief Strips surrounding matching single or double quotes and outer whitespace
 *        from a user-entered file path (useful when dragging/dropping files into terminal).
 */
std::string stripQuotesAndWhitespace(const std::string& raw) {
    std::string s = ConsoleUI::trim(raw);
    if (s.size() >= 2 &&
        ((s.front() == '"' && s.back() == '"') ||
         (s.front() == '\'' && s.back() == '\''))) {
        s = ConsoleUI::trim(s.substr(1, s.size() - 2));
    }
    return s;
}

/**
 * @brief Splits a single line by a simple non-CSV delimiter (`|`, `\t`, or `;`)
 *        and trims whitespace around each field.
 */
std::vector<std::string> splitByDelimiter(const std::string& line, char delim) {
    std::vector<std::string> fields;
    std::string current;
    for (char ch : line) {
        if (ch == delim) {
            fields.push_back(ConsoleUI::trim(current));
            current.clear();
        } else {
            current.push_back(ch);
        }
    }
    fields.push_back(ConsoleUI::trim(current));
    return fields;
}

/**
 * @brief Parses a comma-separated line while respecting RFC 4180 quoted fields
 *        (e.g., `"Ali, Bin Abu"` stays one field, and `""` inside quotes becomes `"`).
 */
std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> fields;
    std::string current;
    bool inQuotes = false;

    for (std::size_t i = 0; i < line.size(); ++i) {
        char ch = line[i];
        if (inQuotes) {
            if (ch == '"') {
                // Escaped quote `""` inside a quoted field becomes a literal `"`
                if (i + 1 < line.size() && line[i + 1] == '"') {
                    current.push_back('"');
                    ++i;
                } else {
                    // Closing quote ends quoted mode
                    inQuotes = false;
                }
            } else {
                current.push_back(ch);
            }
        } else {
            // Opening quote at the start of a field
            if (ch == '"' && ConsoleUI::trim(current).empty()) {
                current.clear();
                inQuotes = true;
            } else if (ch == ',') {
                fields.push_back(ConsoleUI::trim(current));
                current.clear();
            } else {
                current.push_back(ch);
            }
        }
    }
    fields.push_back(ConsoleUI::trim(current));
    return fields;
}

/**
 * @brief Auto-detects the delimiter used by an import line (`|`, `\t`, `;`, or `,`)
 *        after stripping any trailing Windows CR (`\r`) character.
 */
std::vector<std::string> parseDelimitedRecord(std::string line) {
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    if (line.find('|') != std::string::npos) {
        return splitByDelimiter(line, '|');
    }
    if (line.find('\t') != std::string::npos) {
        return splitByDelimiter(line, '\t');
    }
    if (line.find(';') != std::string::npos) {
        return splitByDelimiter(line, ';');
    }
    return splitCsvLine(line);
}

/**
 * @brief Strictly parses a floating-point number within [minVal, maxVal].
 *        Rejects empty strings, trailing non-numeric text, NaN/Inf, and out-of-range values.
 */
bool parseStrictDouble(const std::string& raw, double minVal, double maxVal, double& outVal) {
    if (raw.empty()) {
        return false;
    }
    try {
        std::size_t idx = 0;
        double val = std::stod(raw, &idx);
        if (idx != raw.size() || !std::isfinite(val)) {
            return false;
        }
        if (val < minVal || val > maxVal) {
            return false;
        }
        outVal = val;
        return true;
    } catch (...) {
        return false;
    }
}

/**
 * @brief Strictly parses an integer within [minVal, maxVal] with no trailing characters.
 */
bool parseStrictInt(const std::string& raw, int minVal, int maxVal, int& outVal) {
    if (raw.empty()) {
        return false;
    }
    try {
        std::size_t idx = 0;
        int val = std::stoi(raw, &idx);
        if (idx != raw.size()) {
            return false;
        }
        if (val < minVal || val > maxVal) {
            return false;
        }
        outVal = val;
        return true;
    } catch (...) {
        return false;
    }
}

/**
 * @brief Heuristic to detect whether the first non-comment row in an import file is a column header.
 */
bool isHeaderRow(const std::vector<std::string>& cols) {
    if (cols.empty()) {
        return false;
    }
    std::string c0 = ConsoleUI::toUpper(cols[0]);
    if (c0 == "MATRIC_NO" || c0 == "MATRIC" || c0 == "MATRIC NO" || c0 == "STUDENT_MATRIC") {
        return true;
    }
    if (cols.size() >= 4 && ConsoleUI::toUpper(cols[3]) == "CGPA") {
        return true;
    }
    return false;
}

/**
 * @brief Validates and maps tokenized columns [0..9] into a `StudentRecord`.
 *
 * Expected columns:
 *   0: matric_no (1-20 chars, uppercased)
 *   1: full_name (1-100 chars)
 *   2: course    (1-20 chars, uppercased)
 *   3: cgpa      (0.00-4.00)
 *   4: gpa       (0.00-4.00)
 *   5: lab_assessment    (0.0-100.0)
 *   6: continuous_assess (0.0-100.0)
 *   7: record_type       (optional; defaults to ACTIVE)
 *   8: actual_outcome    (required 0/1 if HISTORICAL; optional/empty/NULL if ACTIVE)
 *   9: advisor           (optional; username, user_id, or full_name — parsed separately)
 */
bool parseStudentImportRow(const std::vector<std::string>& cols,
                           StudentRecord& out,
                           std::string& errorMsg) {
    if (cols.size() < 7 || cols.size() > 10) {
        errorMsg = "Expected 7 to 10 columns, got " + std::to_string(cols.size());
        return false;
    }

    out.matricNo = ConsoleUI::toUpper(cols[0]);
    if (out.matricNo.empty() || out.matricNo.size() > 20) {
        errorMsg = "Invalid matric_no (must be 1-20 characters)";
        return false;
    }

    out.fullName = cols[1];
    if (out.fullName.empty() || out.fullName.size() > 100) {
        errorMsg = "Invalid full_name (must be 1-100 characters)";
        return false;
    }

    out.course = ConsoleUI::toUpper(cols[2]);
    if (out.course.empty() || out.course.size() > 20) {
        errorMsg = "Invalid course (must be 1-20 characters)";
        return false;
    }

    if (!parseStrictDouble(cols[3], 0.0, 4.0, out.cgpa)) {
        errorMsg = "Invalid CGPA '" + cols[3] + "' (must be 0.00-4.00)";
        return false;
    }
    if (!parseStrictDouble(cols[4], 0.0, 4.0, out.gpa)) {
        errorMsg = "Invalid GPA '" + cols[4] + "' (must be 0.00-4.00)";
        return false;
    }
    if (!parseStrictDouble(cols[5], 0.0, 100.0, out.labAssessment)) {
        errorMsg = "Invalid Lab Assessment '" + cols[5] + "' (must be 0.0-100.0)";
        return false;
    }
    if (!parseStrictDouble(cols[6], 0.0, 100.0, out.continuousAssess)) {
        errorMsg = "Invalid Continuous Assessment '" + cols[6] + "' (must be 0.0-100.0)";
        return false;
    }

    // Optional column 7: record_type defaults to ACTIVE
    out.recordType = "ACTIVE";
    if (cols.size() >= 8 && !cols[7].empty()) {
        std::string rType = ConsoleUI::toUpper(cols[7]);
        if (rType != "ACTIVE" && rType != "HISTORICAL") {
            errorMsg = "Invalid record_type '" + cols[7] + "' (must be ACTIVE or HISTORICAL)";
            return false;
        }
        out.recordType = rType;
    }

    // Optional column 8: actual_outcome is mandatory for HISTORICAL rows, disallowed for ACTIVE
    out.hasActualOutcome = false;
    out.actualOutcome = 0;
    if (out.recordType == "HISTORICAL") {
        if (cols.size() < 9 || !parseStrictInt(cols[8], 0, 1, out.actualOutcome)) {
            errorMsg = "HISTORICAL record requires actual_outcome (0 or 1) in column 9";
            return false;
        }
        out.hasActualOutcome = true;
    } else if (cols.size() >= 9 && !cols[8].empty()) {
        std::string upperOutcome = ConsoleUI::toUpper(cols[8]);
        if (upperOutcome != "NULL" && upperOutcome != "NONE" && upperOutcome != "-") {
            errorMsg = "ACTIVE record should not have actual_outcome '" + cols[8] + "'";
            return false;
        }
    }

    return true;
}

/**
 * @brief Generates a ready-to-edit template file if the user specifies a path that doesn't exist yet.
 */
bool writeSampleImportFile(const std::string& path) {
    std::ofstream out(path);
    if (!out.is_open()) {
        return false;
    }
    out << "# Student Batch Import Template (.txt or .csv)\n"
        << "# Delimiters supported: comma (,), pipe (|), semicolon (;), or tab\n"
        << "# Columns: matric_no, full_name, course, cgpa, gpa, lab_assessment, continuous_assess [, record_type, actual_outcome, advisor]\n"
        << "# Note: record_type defaults to ACTIVE. For HISTORICAL records, set actual_outcome to 0 (Safe) or 1 (Failed/Probation).\n"
        << "#       advisor (col 10, optional) may be an advisor username (e.g. advisor2), user_id, or full name.\n"
        << "matric_no,full_name,course,cgpa,gpa,lab_assessment,continuous_assess,record_type,actual_outcome,advisor\n"
        << "B032410201,Nurul Iman Binti Zainal,BAXI,3.68,3.72,88.0,85.5,ACTIVE,,advisor\n"
        << "B032410202,Jason Lim Wei Jie,BITP,2.75,2.20,61.0,57.5,ACTIVE,,advisor2\n"
        << "B032410203,Syahmi Hakim Bin Razali,BITS,1.82,1.40,37.0,34.5,ACTIVE,,advisor3\n";
    return out.good();
}

} // namespace

// ============================================================================
// StudentManager Implementation
// ============================================================================

StudentManager::StudentManager(Database& db, RiskEngine& engine)
    : db_(db), engine_(engine) {}

/**
 * @brief Stores the callback function (`std::move` avoids copying the std::function wrapper).
 */
void StudentManager::setInterventionCallback(InterventionPromptFn cb) {
    onCreateIntervention_ = std::move(cb);
}

/**
 * @brief Checks if a newly added/updated ACTIVE student is HIGH or MEDIUM risk.
 *
 * If so, queries `interventions` first to see if they already have an OPEN or IN_PROGRESS
 * case; if none exists, alerts the advisor and offers to create one immediately via callback.
 */
void StudentManager::promptInterventionIfFlagged(const StudentRecord& s) {
    if (s.recordType != "ACTIVE" || (s.riskLevel != "HIGH" && s.riskLevel != "MEDIUM")) {
        return;
    }

    std::ostringstream checkSql;
    checkSql << "SELECT COUNT(*) FROM interventions "
             << "WHERE student_id = " << s.studentId
             << " AND status IN ('OPEN', 'IN_PROGRESS')";
    MysqlResult res = db_.query(checkSql.str());
    if (res.valid()) {
        MYSQL_ROW row = res.fetchRow();
        int activeCount = (row && row[0]) ? std::atoi(row[0]) : 0;
        if (activeCount > 0) {
            std::cout << ConsoleUI::CYAN << "\n  [INFO] Student already has " << activeCount
                      << " active (OPEN/IN_PROGRESS) intervention case(s).\n"
                      << ConsoleUI::RESET;
            return;
        }
    }

    const char* color = (s.riskLevel == "HIGH") ? ConsoleUI::RED : ConsoleUI::YELLOW;
    std::cout << color << "\n  [ALERT] Student " << s.matricNo << " (" << s.fullName
              << ") is flagged as " << s.riskLevel
              << " RISK with no active intervention!\n" << ConsoleUI::RESET;

    if (onCreateIntervention_ &&
        ConsoleUI::confirmAction("  Create an early intervention case for this student now?")) {
        onCreateIntervention_(s);
    }
}

/**
 * @brief Fetches all Academic Advisor accounts (`role = 'ADVISOR'`) ordered alphabetically.
 */
std::vector<AdvisorOption> StudentManager::fetchAdvisors() {
    std::vector<AdvisorOption> list;
    MysqlResult res = db_.query(
        "SELECT user_id, username, full_name FROM users "
        "WHERE role = 'ADVISOR' ORDER BY full_name ASC, user_id ASC");
    if (!res.valid()) {
        return list;
    }
    MYSQL_ROW row;
    while ((row = res.fetchRow()) != nullptr) {
        AdvisorOption a;
        a.userId   = row[0] ? std::atoi(row[0]) : 0;
        a.username = row[1] ? row[1] : "";
        a.fullName = row[2] ? row[2] : "";
        list.push_back(a);
    }
    return list;
}

/**
 * @brief Displays a numbered list of Academic Advisors and lets the user choose one.
 *
 * @param currentAdvisorId Currently assigned `user_id` (0 if Unassigned).
 * @param allowKeepCurrent If true (used during Update), adds an option to keep the current assignment.
 * @param outAdvisorName   Optional output string populated with the chosen advisor's full name.
 * @return Selected `users.user_id`, or 0 for Unassigned.
 */
int StudentManager::promptSelectAdvisor(int currentAdvisorId,
                                        bool allowKeepCurrent,
                                        std::string* outAdvisorName,
                                        const std::string& heading) {
    auto advisors = fetchAdvisors();
    std::string currentName = "Unassigned";
    for (const auto& a : advisors) {
        if (a.userId == currentAdvisorId) {
            currentName = a.fullName;
            break;
        }
    }

    std::cout << "\n  " << heading << "\n"
              << "    [0] Unassigned\n";
    for (std::size_t i = 0; i < advisors.size(); ++i) {
        std::cout << "    [" << (i + 1) << "] " << advisors[i].fullName
                  << " (" << advisors[i].username << ")";
        if (advisors[i].userId == currentAdvisorId) {
            std::cout << ConsoleUI::CYAN << " [Current]" << ConsoleUI::RESET;
        }
        std::cout << "\n";
    }

    int maxOpt = static_cast<int>(advisors.size());
    if (allowKeepCurrent) {
        int keepOpt = maxOpt + 1;
        std::cout << "    [" << keepOpt << "] Keep Current (" << currentName << ")\n";
        int sel = ConsoleUI::readInt("  Select advisor [0-" + std::to_string(keepOpt) + "]: ", 0, keepOpt);
        if (sel == keepOpt) {
            if (outAdvisorName) *outAdvisorName = currentName;
            return currentAdvisorId;
        }
        if (sel == 0) {
            if (outAdvisorName) *outAdvisorName = "Unassigned";
            return 0;
        }
        const auto& chosen = advisors[static_cast<std::size_t>(sel - 1)];
        if (outAdvisorName) *outAdvisorName = chosen.fullName;
        return chosen.userId;
    }

    int sel = ConsoleUI::readInt("  Select advisor [0-" + std::to_string(maxOpt) + "]: ", 0, maxOpt);
    if (sel == 0) {
        if (outAdvisorName) *outAdvisorName = "Unassigned";
        return 0;
    }
    const auto& chosen = advisors[static_cast<std::size_t>(sel - 1)];
    if (outAdvisorName) *outAdvisorName = chosen.fullName;
    return chosen.userId;
}

/**
 * @brief Converts a `MYSQL_ROW` (array of 15 C-strings) into a strongly-typed `StudentRecord`.
 *        Column order matches the SELECT list in `fetchStudents()`.
 */
StudentRecord StudentManager::mapRow(MYSQL_ROW row) const {
    StudentRecord s;
    s.studentId        = row[0] ? std::atoi(row[0]) : 0;
    s.matricNo         = row[1] ? row[1] : "";
    s.fullName         = row[2] ? row[2] : "";
    s.course           = row[3] ? row[3] : "";
    s.cgpa             = row[4] ? std::atof(row[4]) : 0.0;
    s.gpa              = row[5] ? std::atof(row[5]) : 0.0;
    s.labAssessment    = row[6] ? std::atof(row[6]) : 0.0;
    s.continuousAssess = row[7] ? std::atof(row[7]) : 0.0;
    s.riskScore        = row[8] ? std::atof(row[8]) : 0.0;
    s.riskLevel        = row[9] ? row[9] : "LOW";
    s.recordType       = row[10] ? row[10] : "ACTIVE";
    // actual_outcome is NULL for ACTIVE rows, so check for nullptr explicitly
    if (row[11] != nullptr) {
        s.hasActualOutcome = true;
        s.actualOutcome = std::atoi(row[11]);
    }
    s.updatedAt   = row[12] ? row[12] : "";
    s.advisorId   = row[13] ? std::atoi(row[13]) : 0;
    s.advisorName = row[14] ? row[14] : "Unassigned";
    return s;
}

/**
 * @brief Queries `students` (left-joined with `users` for advisor name) with optional
 *        SQL WHERE and ORDER BY clauses.
 */
std::vector<StudentRecord> StudentManager::fetchStudents(const std::string& whereClause,
                                                         const std::string& orderBy) {
    std::vector<StudentRecord> list;
    std::ostringstream sql;
    sql << "SELECT s.student_id, s.matric_no, s.full_name, s.course, s.cgpa, s.gpa, "
           "s.lab_assessment, s.continuous_assess, s.risk_score, s.risk_level, "
           "s.record_type, s.actual_outcome, s.updated_at, "
           "s.advisor_id, COALESCE(u.full_name, 'Unassigned') AS advisor_name "
           "FROM students s "
           "LEFT JOIN users u ON s.advisor_id = u.user_id ";
    if (!whereClause.empty()) {
        sql << "WHERE " << whereClause << " ";
    }
    if (!orderBy.empty()) {
        sql << "ORDER BY " << orderBy;
    }

    MysqlResult res = db_.query(sql.str());
    if (!res.valid()) {
        std::cout << ConsoleUI::RED << "  Query error: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
        return list;
    }

    MYSQL_ROW row;
    while ((row = res.fetchRow()) != nullptr) {
        list.push_back(mapRow(row));
    }
    return list;
}

/**
 * @brief Finds a single student by either numeric `student_id` or case-insensitive `matric_no`.
 */
std::optional<StudentRecord> StudentManager::findByMatricOrId(const std::string& key) {
    std::string trimmed = ConsoleUI::trim(key);
    if (trimmed.empty()) {
        return std::nullopt;
    }

    bool allDigits = std::all_of(trimmed.begin(), trimmed.end(), [](unsigned char ch) {
        return std::isdigit(ch) != 0;
    });

    std::ostringstream where;
    if (allDigits) {
        where << "s.student_id = " << trimmed << " OR UPPER(s.matric_no) = UPPER('"
              << db_.escapeString(trimmed) << "')";
    } else {
        where << "UPPER(s.matric_no) = UPPER('" << db_.escapeString(trimmed) << "')";
    }

    auto rows = fetchStudents(where.str(), "s.student_id ASC");
    if (rows.empty()) {
        return std::nullopt;
    }
    return rows.front();
}

/**
 * @brief Prints a fixed-width console table of `StudentRecord` rows with ANSI risk badges.
 */
void StudentManager::printStudentTable(const std::vector<StudentRecord>& rows) {
    if (rows.empty()) {
        std::cout << ConsoleUI::YELLOW << "  No matching student records found.\n"
                  << ConsoleUI::RESET;
        return;
    }

    std::cout << "\n" << ConsoleUI::BOLD
              << std::left
              << std::setw(4)  << "ID"
              << std::setw(12) << "Matric"
              << std::setw(26) << "Full Name"
              << std::setw(7)  << "Course"
              << std::right
              << std::setw(6)  << "CGPA"
              << std::setw(6)  << "GPA"
              << std::setw(7)  << "Lab%"
              << std::setw(7)  << "CA%"
              << std::setw(8)  << "Score"
              << "  " << std::left << std::setw(15) << "Risk Badge"
              << std::setw(24) << "Advisor"
              << "Type"
              << ConsoleUI::RESET << "\n"
              << std::string(134, '-') << "\n";

    std::cout << std::fixed;
    for (const auto& s : rows) {
        std::cout << std::left
                  << std::setw(4)  << s.studentId
                  << std::setw(12) << s.matricNo
                  << std::setw(26) << ConsoleUI::truncateText(s.fullName, 24)
                  << std::setw(7)  << s.course
                  << std::right
                  << std::setw(6)  << std::setprecision(2) << s.cgpa
                  << std::setw(6)  << std::setprecision(2) << s.gpa
                  << std::setw(7)  << std::setprecision(1) << s.labAssessment
                  << std::setw(7)  << std::setprecision(1) << s.continuousAssess
                  << std::setw(8)  << std::setprecision(2) << s.riskScore
                  << "  " << ConsoleUI::riskBadge(s.riskLevel);

        // Why manual padding? `riskBadge()` embeds invisible ANSI escape bytes (e.g. "\033[1m\033[31m"),
        // which `std::setw` would count as visible characters and misalign subsequent columns.
        // Visible lengths: "[MEDIUM RISK]" = 13, "[HIGH RISK]" = 11, "[LOW RISK]" = 10.
        std::size_t badgeLen = (s.riskLevel == "MEDIUM") ? 13 :
                               (s.riskLevel == "HIGH")   ? 11 : 10;
        if (badgeLen < 15) {
            std::cout << std::string(15 - badgeLen, ' ');
        }
        std::cout << std::left
                  << std::setw(24) << ConsoleUI::truncateText(s.advisorName, 22)
                  << s.recordType << "\n";
    }
    std::cout << std::string(134, '-') << "\n"
              << "  Total records: " << rows.size() << "\n";
}

/**
 * @brief Prints a detailed profile card for a single student, optionally displaying
 *        the AI deficit vector (d1..d5), weighted score, and ML probability breakdown.
 */
void StudentManager::printStudentDetails(const StudentRecord& s, const RiskResult* breakdown) {
    ConsoleUI::printSubHeader("Student Profile & Risk Assessment");
    std::cout << std::fixed << std::setprecision(2)
              << "  Student ID            : " << s.studentId << "\n"
              << "  Matric No             : " << s.matricNo << "\n"
              << "  Full Name             : " << s.fullName << "\n"
              << "  Course                : " << s.course << "\n"
              << "  Academic Advisor      : " << s.advisorName << "\n"
              << "  Record Type           : " << s.recordType << "\n"
              << "  CGPA                  : " << s.cgpa << " / 4.00\n"
              << "  Latest GPA            : " << s.gpa  << " / 4.00\n"
              << "  Lab Assessment        : " << s.labAssessment << "%\n"
              << "  Continuous Assessment : " << s.continuousAssess << "%\n"
              << "  Final Risk Score      : " << s.riskScore << " / 100.00  "
              << ConsoleUI::riskBadge(s.riskLevel) << "\n";

    if (s.recordType == "HISTORICAL" && s.hasActualOutcome) {
        std::cout << "  Actual Outcome        : "
                  << (s.actualOutcome == 1 ? "1 (Failed / Probation)" : "0 (Safe / Passed)")
                  << "\n";
    }

    if (breakdown != nullptr) {
        std::cout << "\n  AI Risk Breakdown:\n"
                  << std::setprecision(3)
                  << "    Deficits (d1..d5)   : CGPA=" << breakdown->d1
                  << ", GPA=" << breakdown->d2
                  << ", Lab=" << breakdown->d3
                  << ", CA="  << breakdown->d4
                  << ", Drop=" << breakdown->d5 << "\n"
                  << std::setprecision(2)
                  << "    Weighted Score      : " << breakdown->weightedScore << " / 100.00\n"
                  << "    ML Probability      : " << breakdown->mlProbability << "%\n"
                  << "    Hybrid Risk Score   : " << breakdown->finalScore << " / 100.00\n";
    }
}

/**
 * @brief 2.1 Create: Prompts for a new student's details and assessment marks, runs
 *        `RiskEngine::evaluate()`, inserts into MySQL, and prompts for intervention if flagged.
 */
void StudentManager::addStudent() {
    ConsoleUI::printSubHeader("2.1 Add Student & Academic Assessment Marks");

    std::string matric = ConsoleUI::toUpper(ConsoleUI::readLine("  Matric No (e.g. B032410200): "));
    if (matric.empty() && std::cin.eof()) return;

    // Enforce unique matric_no before collecting the rest of the form
    if (findByMatricOrId(matric).has_value()) {
        std::cout << ConsoleUI::RED << "  A student with Matric No '" << matric
                  << "' already exists.\n" << ConsoleUI::RESET;
        return;
    }

    std::string fullName = ConsoleUI::readLine("  Full Name                  : ");
    std::string course   = ConsoleUI::toUpper(ConsoleUI::readLine("  Course (e.g. BAXI/BAXZ/BITP/BITS): "));
    double cgpa          = ConsoleUI::readDouble("  Cumulative CGPA (0.00-4.00): ", 0.0, 4.0);
    double gpa           = ConsoleUI::readDouble("  Latest GPA      (0.00-4.00): ", 0.0, 4.0);
    double lab           = ConsoleUI::readDouble("  Lab Assessment  (0.0-100.0): ", 0.0, 100.0);
    double ca            = ConsoleUI::readDouble("  Continuous Ass. (0.0-100.0): ", 0.0, 100.0);

    std::cout << "  Record Type: [1] ACTIVE (Current Cohort)  [2] HISTORICAL (ML Training)\n";
    int typeChoice = ConsoleUI::readInt("  Select record type [1-2]: ", 1, 2);
    std::string recordType = (typeChoice == 2) ? "HISTORICAL" : "ACTIVE";
    std::string outcomeSql = "NULL";
    int actualOutcome = 0;
    bool hasOutcome = false;

    // HISTORICAL records require a known ground-truth label for supervised ML training
    if (recordType == "HISTORICAL") {
        actualOutcome = ConsoleUI::readInt("  Actual Outcome (0 = Safe/Passed, 1 = Failed/Probation): ", 0, 1);
        outcomeSql = std::to_string(actualOutcome);
        hasOutcome = true;
    }

    std::string advisorName = "Unassigned";
    int advisorId = promptSelectAdvisor(0, false, &advisorName);

    // Automatically compute the hybrid risk score before persisting
    RiskResult eval = engine_.evaluate(cgpa, gpa, lab, ca);
    std::string advisorSql = (advisorId > 0) ? std::to_string(advisorId) : "NULL";

    std::ostringstream sql;
    sql << std::fixed << std::setprecision(2)
        << "INSERT INTO students "
           "(matric_no, full_name, course, cgpa, gpa, lab_assessment, continuous_assess, "
           "risk_score, risk_level, record_type, actual_outcome, advisor_id) VALUES ('"
        << db_.escapeString(matric) << "', '"
        << db_.escapeString(fullName) << "', '"
        << db_.escapeString(course) << "', "
        << cgpa << ", " << gpa << ", " << lab << ", " << ca << ", "
        << eval.finalScore << ", '" << db_.escapeString(eval.riskLevel) << "', '"
        << recordType << "', " << outcomeSql << ", " << advisorSql << ")";

    if (!db_.execute(sql.str())) {
        std::cout << ConsoleUI::RED << "  Failed to add student: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
        return;
    }

    // Populate an in-memory StudentRecord using the generated AUTO_INCREMENT ID
    StudentRecord created;
    created.studentId        = static_cast<int>(db_.lastInsertId());
    created.matricNo         = matric;
    created.fullName         = fullName;
    created.course           = course;
    created.cgpa             = cgpa;
    created.gpa              = gpa;
    created.labAssessment    = lab;
    created.continuousAssess = ca;
    created.riskScore        = eval.finalScore;
    created.riskLevel        = eval.riskLevel;
    created.recordType       = recordType;
    created.hasActualOutcome = hasOutcome;
    created.actualOutcome    = actualOutcome;
    created.advisorId        = advisorId;
    created.advisorName      = advisorName;

    std::cout << ConsoleUI::GREEN << "\n  [OK] Student record saved successfully!\n"
              << ConsoleUI::RESET;
    printStudentDetails(created, &eval);
    promptInterventionIfFlagged(created);
}

/**
 * @brief 2.5 Batch Import: Reads student records from a `.txt` or `.csv` file, evaluates
 *        their AI risk scores, previews the batch, and saves them inside an atomic MySQL
 *        transaction (all-or-nothing via `START TRANSACTION`, `COMMIT`, and `ROLLBACK`).
 */
void StudentManager::importStudentsFromFile() {
    ConsoleUI::printSubHeader("2.5 Batch Import Students from File (.txt / .csv)");
    std::cout << "  Accepted delimiters : comma (,), pipe (|), semicolon (;), or tab\n"
              << "  Required columns    : matric_no, full_name, course, cgpa, gpa, lab_%, ca_%\n"
              << "  Optional columns    : record_type (ACTIVE/HISTORICAL), actual_outcome (0/1), advisor\n"
              << "  Notes               : Blank lines, '#' comments, and header rows are skipped.\n"
              << "  Example line        : B032410201, Nurul Iman, BAXI, 3.68, 3.72, 88.0, 85.5\n\n";

    std::string rawPath = ConsoleUI::readLine(
        "  Enter file path [students_import.txt] (or '0' to cancel): ", true);
    if (std::cin.eof() || rawPath == "0") {
        std::cout << "  Import cancelled.\n";
        return;
    }

    std::string filePath = rawPath.empty() ? "students_import.txt" : stripQuotesAndWhitespace(rawPath);
    if (filePath.empty()) {
        std::cout << "  Import cancelled.\n";
        return;
    }

    // Open in binary mode so we can reliably inspect raw UTF-8 BOM bytes and CRLF endings
    std::ifstream in(filePath, std::ios::binary);
    if (!in.is_open()) {
        std::cout << ConsoleUI::RED << "  Could not open file '" << filePath << "'.\n"
                  << ConsoleUI::RESET;
        if (ConsoleUI::confirmAction("  Generate a sample template file at '" + filePath + "'?")) {
            if (writeSampleImportFile(filePath)) {
                std::cout << ConsoleUI::GREEN << "  [OK] Sample template created at '" << filePath
                          << "'. Edit it and re-run Batch Import.\n" << ConsoleUI::RESET;
            } else {
                std::cout << ConsoleUI::RED << "  Failed to write template file '" << filePath
                          << "'.\n" << ConsoleUI::RESET;
            }
        }
        return;
    }

    // Load AI parameters and advisor directory once before looping over all lines
    AIParameters params = engine_.loadParameters();
    std::vector<AdvisorOption> advisors = fetchAdvisors();

    struct ParseError {
        int lineNum;
        std::string message;
    };
    struct ImportedRow {
        StudentRecord record;
        bool hasAdvisorColumn = false; // Tracks whether column 10 was provided on this row
    };

    std::vector<ImportedRow> parsedRows;
    std::vector<StudentRecord> parsedRecords;
    std::vector<ParseError> errors;
    std::unordered_set<std::string> seenMatricsInFile; // Detects duplicate matric numbers within the file

    std::string line;
    int lineNum = 0;
    bool checkedHeader = false;

    // Phase 1: Parse and validate every non-comment line in the file
    while (std::getline(in, line)) {
        ++lineNum;
        // Strip UTF-8 Byte Order Mark (0xEF 0xBB 0xBF) if saved by Excel / Notepad
        if (lineNum == 1 && line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }

        std::string trimmed = ConsoleUI::trim(line);
        // Skip empty lines and comment lines starting with '#' or '//'
        if (trimmed.empty() || trimmed[0] == '#' ||
            (trimmed.size() >= 2 && trimmed[0] == '/' && trimmed[1] == '/')) {
            continue;
        }

        std::vector<std::string> cols = parseDelimitedRecord(line);
        // Check only the first data line to see if it's a header row
        if (!checkedHeader) {
            checkedHeader = true;
            if (isHeaderRow(cols)) {
                continue;
            }
        }

        StudentRecord rec;
        std::string errMsg;
        if (!parseStudentImportRow(cols, rec, errMsg)) {
            errors.push_back({lineNum, errMsg});
            continue;
        }

        // Optional column 10: resolve advisor by user_id, username, or full_name
        bool hasAdvisorCol = false;
        if (cols.size() >= 10 && !cols[9].empty()) {
            std::string advUpper = ConsoleUI::toUpper(cols[9]);
            if (advUpper == "NULL" || advUpper == "NONE" || advUpper == "UNASSIGNED" || advUpper == "-") {
                hasAdvisorCol = true;
                rec.advisorId = 0;
                rec.advisorName = "Unassigned";
            } else {
                bool matched = false;
                for (const auto& a : advisors) {
                    if (std::to_string(a.userId) == cols[9] ||
                        ConsoleUI::toUpper(a.username) == advUpper ||
                        ConsoleUI::toUpper(a.fullName) == advUpper) {
                        rec.advisorId = a.userId;
                        rec.advisorName = a.fullName;
                        hasAdvisorCol = true;
                        matched = true;
                        break;
                    }
                }
                if (!matched) {
                    errors.push_back({lineNum, "Unknown advisor '" + cols[9] + "' in column 10"});
                    continue;
                }
            }
        }

        // Reject duplicate matric_no within the same import file
        if (!seenMatricsInFile.insert(rec.matricNo).second) {
            errors.push_back({lineNum, "Duplicate matric_no '" + rec.matricNo + "' inside file (skipped)"});
            continue;
        }

        // Compute hybrid risk score and risk level immediately for preview and DB storage
        RiskResult eval = engine_.evaluate(rec.cgpa, rec.gpa, rec.labAssessment,
                                           rec.continuousAssess, params);
        rec.riskScore = eval.finalScore;
        rec.riskLevel = eval.riskLevel;
        parsedRecords.push_back(rec);
        parsedRows.push_back({std::move(rec), hasAdvisorCol});
    }
    in.close();

    // Report any line-level parse/validation errors (capped at 15 lines for readability)
    if (!errors.empty()) {
        std::cout << ConsoleUI::YELLOW << "\n  Skipped " << errors.size()
                  << " invalid/duplicate line(s):\n" << ConsoleUI::RESET;
        constexpr std::size_t MAX_SHOWN_ERRORS = 15;
        for (std::size_t i = 0; i < errors.size() && i < MAX_SHOWN_ERRORS; ++i) {
            std::cout << "    Line " << errors[i].lineNum << ": " << errors[i].message << "\n";
        }
        if (errors.size() > MAX_SHOWN_ERRORS) {
            std::cout << "    ... and " << (errors.size() - MAX_SHOWN_ERRORS) << " more.\n";
        }
    }

    if (parsedRecords.empty()) {
        std::cout << ConsoleUI::RED << "\n  No valid student records found in '" << filePath
                  << "'.\n" << ConsoleUI::RESET;
        return;
    }

    // Phase 2: Query existing matric numbers from MySQL to classify new vs. duplicate records
    std::unordered_set<std::string> existingMatrics;
    MysqlResult existingRes = db_.query("SELECT UPPER(matric_no) FROM students");
    if (!existingRes.valid()) {
        std::cout << ConsoleUI::RED << "  Failed to check existing students: "
                  << db_.lastError() << "\n" << ConsoleUI::RESET;
        return;
    }
    MYSQL_ROW row;
    while ((row = existingRes.fetchRow()) != nullptr) {
        if (row[0] != nullptr) {
            existingMatrics.insert(row[0]);
        }
    }

    int newCount = 0;
    int existingCount = 0;
    for (const auto& rec : parsedRecords) {
        if (existingMatrics.count(rec.matricNo) > 0) {
            ++existingCount;
        } else {
            ++newCount;
        }
    }

    std::cout << ConsoleUI::CYAN << "\n  Parsed " << parsedRecords.size()
              << " valid record(s): " << newCount << " new, "
              << existingCount << " already in database.\n" << ConsoleUI::RESET;

    // Preview up to 20 parsed students with their computed risk scores before committing
    constexpr std::size_t PREVIEW_LIMIT = 20;
    if (parsedRecords.size() <= PREVIEW_LIMIT) {
        printStudentTable(parsedRecords);
    } else {
        std::vector<StudentRecord> preview(parsedRecords.begin(),
                                           parsedRecords.begin() + PREVIEW_LIMIT);
        printStudentTable(preview);
        std::cout << ConsoleUI::DIM << "  (Showing first " << PREVIEW_LIMIT
                  << " of " << parsedRecords.size() << " parsed records)\n" << ConsoleUI::RESET;
    }

    // Phase 3: Ask how to handle matric numbers that already exist in MySQL
    bool updateExisting = false;
    if (existingCount > 0) {
        std::cout << "\n  Existing Matric No handling:\n"
                  << "  [1] Skip existing students (import new records only)\n"
                  << "  [2] Update existing students (overwrite profile/marks & recalculate risk)\n"
                  << "  [0] Cancel import\n";
        int dupChoice = ConsoleUI::readInt("  Select option [0-2]: ", 0, 2);
        if (dupChoice == 0 || std::cin.eof()) {
            std::cout << "  Import cancelled.\n";
            return;
        }
        updateExisting = (dupChoice == 2);
        if (!updateExisting && newCount == 0) {
            std::cout << ConsoleUI::YELLOW
                      << "  All parsed students already exist and Skip was selected. Nothing to import.\n"
                      << ConsoleUI::RESET;
            return;
        }
    }

    if (!ConsoleUI::confirmAction("\n  Proceed to save changes to MySQL database?")) {
        std::cout << "  Import cancelled.\n";
        return;
    }

    // Phase 4: Execute all INSERT/UPDATE statements inside a single atomic transaction
    // so a failure mid-batch leaves the database completely unchanged.
    if (!db_.execute("START TRANSACTION")) {
        std::cout << ConsoleUI::RED << "  Could not start database transaction: "
                  << db_.lastError() << "\n" << ConsoleUI::RESET;
        return;
    }

    int inserted = 0;
    int updated = 0;
    int skippedExisting = 0;

    for (const auto& item : parsedRows) {
        const StudentRecord& rec = item.record;
        bool exists = existingMatrics.count(rec.matricNo) > 0;
        if (exists && !updateExisting) {
            ++skippedExisting;
            continue;
        }

        std::string outcomeSql = (rec.recordType == "HISTORICAL" && rec.hasActualOutcome)
                                     ? std::to_string(rec.actualOutcome)
                                     : "NULL";
        std::string advisorSql = (rec.advisorId > 0) ? std::to_string(rec.advisorId) : "NULL";

        std::ostringstream sql;
        sql << std::fixed << std::setprecision(2);
        if (exists) {
            sql << "UPDATE students SET "
                << "full_name = '" << db_.escapeString(rec.fullName) << "', "
                << "course = '" << db_.escapeString(rec.course) << "', "
                << "cgpa = " << rec.cgpa << ", "
                << "gpa = " << rec.gpa << ", "
                << "lab_assessment = " << rec.labAssessment << ", "
                << "continuous_assess = " << rec.continuousAssess << ", "
                << "risk_score = " << rec.riskScore << ", "
                << "risk_level = '" << db_.escapeString(rec.riskLevel) << "', "
                << "record_type = '" << rec.recordType << "', "
                << "actual_outcome = " << outcomeSql;
            // Only overwrite existing advisor assignment if column 10 was explicitly provided
            if (item.hasAdvisorColumn) {
                sql << ", advisor_id = " << advisorSql;
            }
            sql << " WHERE UPPER(matric_no) = '" << db_.escapeString(rec.matricNo) << "'";
        } else {
            sql << "INSERT INTO students "
                   "(matric_no, full_name, course, cgpa, gpa, lab_assessment, continuous_assess, "
                   "risk_score, risk_level, record_type, actual_outcome, advisor_id) VALUES ('"
                << db_.escapeString(rec.matricNo) << "', '"
                << db_.escapeString(rec.fullName) << "', '"
                << db_.escapeString(rec.course) << "', "
                << rec.cgpa << ", " << rec.gpa << ", "
                << rec.labAssessment << ", " << rec.continuousAssess << ", "
                << rec.riskScore << ", '" << db_.escapeString(rec.riskLevel) << "', '"
                << rec.recordType << "', " << outcomeSql << ", " << advisorSql << ")";
        }

        if (!db_.execute(sql.str())) {
            std::string err = db_.lastError();
            db_.execute("ROLLBACK"); // Undo all prior writes in this batch
            std::cout << ConsoleUI::RED << "  Database error on '" << rec.matricNo
                      << "': " << err << "\n  Transaction rolled back; no changes saved.\n"
                      << ConsoleUI::RESET;
            return;
        }

        if (exists) {
            ++updated;
        } else {
            ++inserted;
        }
    }

    if (!db_.execute("COMMIT")) {
        std::string err = db_.lastError();
        db_.execute("ROLLBACK");
        std::cout << ConsoleUI::RED << "  Failed to commit import: " << err
                  << "\n" << ConsoleUI::RESET;
        return;
    }

    std::cout << ConsoleUI::GREEN << "\n  [OK] Batch import completed!\n" << ConsoleUI::RESET
              << "    Inserted         : " << inserted << "\n"
              << "    Updated          : " << updated << "\n"
              << "    Skipped existing : " << skippedExisting << "\n"
              << "    Invalid lines    : " << errors.size() << "\n";
}

/**
 * @brief Interactive Active Cohort Browser (Option A): displays the student table and
 *        provides a live toolbar to combine Risk Tier, Academic Advisor, and text filters
 *        with dynamic sorting (Risk Score, Advisor, Name, CGPA, Matric) and student inspection.
 */
void StudentManager::browseActiveStudents() {
    enum class SortMode {
        RISK_DESC,
        ADVISOR_ASC,
        NAME_ASC,
        CGPA_DESC,
        MATRIC_ASC
    };

    std::string tierFilter = "ALL";
    int advisorFilter = -1; // -1 = ALL, 0 = Unassigned, >0 = specific advisor user_id
    std::string advisorFilterLabel = "ALL";
    std::string searchFilter;
    SortMode sortMode = SortMode::RISK_DESC;

    auto sortLabel = [](SortMode mode) -> std::string {
        switch (mode) {
            case SortMode::RISK_DESC:   return "Risk Score (High->Low)";
            case SortMode::ADVISOR_ASC: return "Academic Advisor (A->Z)";
            case SortMode::NAME_ASC:    return "Student Name (A->Z)";
            case SortMode::CGPA_DESC:   return "CGPA (High->Low)";
            case SortMode::MATRIC_ASC:  return "Matric No (A->Z)";
        }
        return "Risk Score (High->Low)";
    };

    while (true) {
        // Build dynamic SQL WHERE clause from active filters
        std::ostringstream where;
        where << "s.record_type = 'ACTIVE'";
        if (tierFilter != "ALL") {
            where << " AND s.risk_level = '" << db_.escapeString(tierFilter) << "'";
        }
        if (advisorFilter == 0) {
            where << " AND s.advisor_id IS NULL";
        } else if (advisorFilter > 0) {
            where << " AND s.advisor_id = " << advisorFilter;
        }
        if (!searchFilter.empty()) {
            std::string esc = db_.escapeString(searchFilter);
            where << " AND (UPPER(s.matric_no) LIKE UPPER('%" << esc << "%') OR "
                  << "UPPER(s.full_name) LIKE UPPER('%" << esc << "%') OR "
                  << "UPPER(COALESCE(u.full_name, 'Unassigned')) LIKE UPPER('%" << esc << "%'))";
        }

        // Build SQL ORDER BY clause from selected sort mode
        std::string orderBy;
        switch (sortMode) {
            case SortMode::RISK_DESC:
                orderBy = "s.risk_score DESC, s.student_id ASC";
                break;
            case SortMode::ADVISOR_ASC:
                orderBy = "CASE WHEN s.advisor_id IS NULL THEN 1 ELSE 0 END ASC, "
                          "u.full_name ASC, s.risk_score DESC, s.student_id ASC";
                break;
            case SortMode::NAME_ASC:
                orderBy = "s.full_name ASC, s.student_id ASC";
                break;
            case SortMode::CGPA_DESC:
                orderBy = "s.cgpa DESC, s.risk_score DESC, s.student_id ASC";
                break;
            case SortMode::MATRIC_ASC:
                orderBy = "s.matric_no ASC";
                break;
        }

        ConsoleUI::printSubHeader("2.2.1 Active Cohort Browser");
        printStudentTable(fetchStudents(where.str(), orderBy));

        // Display current filter/sort state and live toolbar actions
        std::cout << ConsoleUI::CYAN
                  << "  View   : Tier=" << tierFilter
                  << " | Advisor=" << advisorFilterLabel
                  << " | Search=" << (searchFilter.empty() ? "(none)" : ("\"" + searchFilter + "\""))
                  << " | Sort=" << sortLabel(sortMode) << "\n"
                  << ConsoleUI::RESET
                  << "  Actions: [S] Sort   [T] Filter Tier   [A] Filter Advisor   [Q] Search Text\n"
                  << "           [I] Inspect ID/Matric        [R] Reset All        [0] Back\n";

        std::string cmd = ConsoleUI::toUpper(ConsoleUI::readLine("\n  Select action [S/T/A/Q/I/R/0]: "));
        if (std::cin.eof() || cmd == "0" || cmd == "B" || cmd == "BACK") {
            return;
        }

        if (cmd == "S") {
            std::cout << "  Sort by: [1] Risk Score (High->Low)  [2] Academic Advisor (A->Z)  "
                      << "[3] Name (A->Z)  [4] CGPA (High->Low)  [5] Matric No\n";
            int sOpt = ConsoleUI::readInt("  Choose sort [1-5]: ", 1, 5);
            if (sOpt == 1) sortMode = SortMode::RISK_DESC;
            else if (sOpt == 2) sortMode = SortMode::ADVISOR_ASC;
            else if (sOpt == 3) sortMode = SortMode::NAME_ASC;
            else if (sOpt == 4) sortMode = SortMode::CGPA_DESC;
            else if (sOpt == 5) sortMode = SortMode::MATRIC_ASC;
        } else if (cmd == "T") {
            std::cout << "  Risk Tier: [0] ALL   [1] HIGH   [2] MEDIUM   [3] LOW\n";
            int tOpt = ConsoleUI::readInt("  Choose tier [0-3]: ", 0, 3);
            tierFilter = (tOpt == 1) ? "HIGH" : (tOpt == 2) ? "MEDIUM" : (tOpt == 3) ? "LOW" : "ALL";
        } else if (cmd == "A") {
            auto advisors = fetchAdvisors();
            std::cout << "\n  Filter by Academic Advisor:\n"
                      << "    [0] ALL Advisors\n"
                      << "    [1] Unassigned\n";
            for (std::size_t i = 0; i < advisors.size(); ++i) {
                std::cout << "    [" << (i + 2) << "] " << advisors[i].fullName
                          << " (" << advisors[i].username << ")\n";
            }
            int maxOpt = static_cast<int>(advisors.size()) + 1;
            int aOpt = ConsoleUI::readInt("  Select option [0-" + std::to_string(maxOpt) + "]: ", 0, maxOpt);
            if (aOpt == 0) {
                advisorFilter = -1;
                advisorFilterLabel = "ALL";
            } else if (aOpt == 1) {
                advisorFilter = 0;
                advisorFilterLabel = "Unassigned";
            } else {
                const auto& chosen = advisors[static_cast<std::size_t>(aOpt - 2)];
                advisorFilter = chosen.userId;
                advisorFilterLabel = chosen.fullName;
            }
        } else if (cmd == "Q") {
            std::cout << ConsoleUI::DIM
                      << "  Tip: Partial match works! Just enter a few letters or digits (e.g. \"Amirul\", \"Faiz\", or \"114\").\n"
                      << ConsoleUI::RESET;
            searchFilter = ConsoleUI::readLine("  Filter (Matric / Name / Advisor, Enter to clear): ", true);
        } else if (cmd == "I") {
            std::string key = ConsoleUI::readLine("  Enter Student ID or Matric No to inspect: ");
            auto opt = findByMatricOrId(key);
            if (!opt.has_value()) {
                std::cout << ConsoleUI::RED << "  Student '" << key << "' not found.\n"
                          << ConsoleUI::RESET;
            } else {
                RiskResult breakdown = engine_.evaluate(opt->cgpa, opt->gpa,
                                                        opt->labAssessment, opt->continuousAssess);
                printStudentDetails(*opt, &breakdown);
            }
            ConsoleUI::pauseScreen();
        } else if (cmd == "R") {
            tierFilter = "ALL";
            advisorFilter = -1;
            advisorFilterLabel = "ALL";
            searchFilter.clear();
            sortMode = SortMode::RISK_DESC;
        } else {
            std::cout << ConsoleUI::RED << "  Unknown action '" << cmd
                      << "'. Use S, T, A, Q, I, R, or 0.\n" << ConsoleUI::RESET;
        }
    }
}

/**
 * @brief 2.2 Read: Streamlined 3-entry view menu:
 *   [1] Interactive Active Cohort Browser (combine Sort + Tier/Advisor/Text Filters + Inspect)
 *   [2] Quick Search across all students (ACTIVE & HISTORICAL)
 *   [3] View HISTORICAL Training Dataset
 */
void StudentManager::viewAndSearchStudents() {
    ConsoleUI::printSubHeader("2.2 View / Search Student Records");
    std::cout << "  [1] Browse Active Students   (Interactive Sort / Filter / Inspect)\n"
              << "  [2] Quick Search Student     (Matric No, Name, or Advisor)\n"
              << "  [3] View Historical Dataset  (ML Training Records)\n"
              << "  [0] Back\n";

    int choice = ConsoleUI::readInt("\nSelect view option [0-3]: ", 0, 3);
    if (choice == 0 || std::cin.eof()) return;

    if (choice == 1) {
        browseActiveStudents();
    } else if (choice == 2) {
        std::cout << ConsoleUI::DIM
                  << "\n  Tip: Partial match works! Just enter a few letters or digits (e.g. \"Amirul\", \"Faiz\", or \"114\").\n"
                  << ConsoleUI::RESET;
        std::string term = ConsoleUI::readLine("  Search (Matric / Name / Advisor): ");
        std::string esc = db_.escapeString(term);
        auto results = fetchStudents("UPPER(s.matric_no) LIKE UPPER('%" + esc + "%') OR "
                                     "UPPER(s.full_name) LIKE UPPER('%" + esc + "%') OR "
                                     "UPPER(COALESCE(u.full_name, 'Unassigned')) LIKE UPPER('%" + esc + "%')");
        printStudentTable(results);
        if (results.size() == 1) {
            RiskResult breakdown = engine_.evaluate(results[0].cgpa, results[0].gpa,
                                                    results[0].labAssessment,
                                                    results[0].continuousAssess);
            printStudentDetails(results[0], &breakdown);
        }
        ConsoleUI::pauseScreen();
    } else if (choice == 3) {
        printStudentTable(fetchStudents("s.record_type = 'HISTORICAL'", "s.student_id ASC"));
        ConsoleUI::pauseScreen();
    }
}

/**
 * @brief 2.3 Update: Allows editing a student's name, course, and academic marks
 *        (pressing Enter keeps each existing field), automatically recalculates their
 *        hybrid AI risk score, and triggers an intervention prompt if newly flagged.
 */
void StudentManager::updateStudent() {
    ConsoleUI::printSubHeader("2.3 Update Student Profile & Marks (Auto-Recalculates Risk)");
    std::string key = ConsoleUI::readLine("  Enter Student ID or Matric No: ");
    auto opt = findByMatricOrId(key);
    if (!opt.has_value()) {
        std::cout << ConsoleUI::RED << "  Student '" << key << "' not found.\n"
                  << ConsoleUI::RESET;
        return;
    }

    StudentRecord s = *opt;
    printStudentDetails(s);

    std::cout << "\n  Enter new values (press [Enter] to keep current value):\n";
    std::string newName = ConsoleUI::readLine("  Full Name [" + s.fullName + "]: ", true);
    if (!newName.empty()) s.fullName = newName;

    std::string newCourse = ConsoleUI::readLine("  Course [" + s.course + "]: ", true);
    if (!newCourse.empty()) s.course = ConsoleUI::toUpper(newCourse);

    std::ostringstream pCgpa, pGpa, pLab, pCa;
    pCgpa << std::fixed << std::setprecision(2) << "  CGPA [" << s.cgpa << "] (0.00-4.00): ";
    pGpa  << std::fixed << std::setprecision(2) << "  GPA  [" << s.gpa  << "] (0.00-4.00): ";
    pLab  << std::fixed << std::setprecision(2) << "  Lab  [" << s.labAssessment << "%] (0-100): ";
    pCa   << std::fixed << std::setprecision(2) << "  CA   [" << s.continuousAssess << "%] (0-100): ";

    s.cgpa             = ConsoleUI::readOptionalDouble(pCgpa.str(), 0.0, 4.0, s.cgpa);
    s.gpa              = ConsoleUI::readOptionalDouble(pGpa.str(),  0.0, 4.0, s.gpa);
    s.labAssessment    = ConsoleUI::readOptionalDouble(pLab.str(),  0.0, 100.0, s.labAssessment);
    s.continuousAssess = ConsoleUI::readOptionalDouble(pCa.str(),   0.0, 100.0, s.continuousAssess);

    s.advisorId = promptSelectAdvisor(s.advisorId, true, &s.advisorName);
    std::string advisorSql = (s.advisorId > 0) ? std::to_string(s.advisorId) : "NULL";

    // Recompute risk score using updated academic metrics
    RiskResult eval = engine_.evaluate(s.cgpa, s.gpa, s.labAssessment, s.continuousAssess);
    s.riskScore = eval.finalScore;
    s.riskLevel = eval.riskLevel;

    std::ostringstream sql;
    sql << std::fixed << std::setprecision(2)
        << "UPDATE students SET "
        << "full_name = '" << db_.escapeString(s.fullName) << "', "
        << "course = '" << db_.escapeString(s.course) << "', "
        << "cgpa = " << s.cgpa << ", "
        << "gpa = " << s.gpa << ", "
        << "lab_assessment = " << s.labAssessment << ", "
        << "continuous_assess = " << s.continuousAssess << ", "
        << "risk_score = " << s.riskScore << ", "
        << "risk_level = '" << db_.escapeString(s.riskLevel) << "', "
        << "advisor_id = " << advisorSql << " "
        << "WHERE student_id = " << s.studentId;

    if (!db_.execute(sql.str())) {
        std::cout << ConsoleUI::RED << "  Update failed: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
        return;
    }

    std::cout << ConsoleUI::GREEN << "\n  [OK] Student updated & risk score recalculated!\n"
              << ConsoleUI::RESET;
    printStudentDetails(s, &eval);
    promptInterventionIfFlagged(s);
}

/**
 * @brief 2.4 Delete: Removes a student record by ID or Matric No after explicit Y/N confirmation.
 *        Because `interventions.student_id` has `ON DELETE CASCADE`, linked interventions are
 *        automatically removed by MySQL.
 */
void StudentManager::deleteStudent() {
    ConsoleUI::printSubHeader("2.4 Delete Student Record");
    std::string key = ConsoleUI::readLine("  Enter Student ID or Matric No to delete: ");
    auto opt = findByMatricOrId(key);
    if (!opt.has_value()) {
        std::cout << ConsoleUI::RED << "  Student '" << key << "' not found.\n"
                  << ConsoleUI::RESET;
        return;
    }

    printStudentDetails(*opt);
    std::cout << ConsoleUI::YELLOW
              << "\n  Warning: Deleting this student will also cascade-delete any linked interventions.\n"
              << ConsoleUI::RESET;

    if (!ConsoleUI::confirmAction("  Confirm permanent deletion of " + opt->matricNo + "?")) {
        std::cout << "  Deletion cancelled.\n";
        return;
    }

    std::ostringstream sql;
    sql << "DELETE FROM students WHERE student_id = " << opt->studentId;
    if (db_.execute(sql.str())) {
        std::cout << ConsoleUI::GREEN << "  [OK] Student record deleted.\n" << ConsoleUI::RESET;
    } else {
        std::cout << ConsoleUI::RED << "  Delete failed: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
    }
}

/**
 * @brief Runs the interactive Module 2.0 menu loop.
 */
void StudentManager::runMenu() {
    while (true) {
        ConsoleUI::printHeader("MODULE 2.0 - STUDENT & ACADEMIC ASSESSMENT MANAGEMENT");
        std::cout << "  [1] Add Student & Assessment Marks (Create)\n"
                  << "  [2] View / Search Student Records (Read)\n"
                  << "  [3] Update Student Profile & Marks (Update -> Auto Risk Recalc)\n"
                  << "  [4] Delete Student Record (Delete)\n"
                  << "  [5] Batch Import Students from File (.txt / .csv)\n"
                  << "  [0] Back to Main Menu\n";

        int choice = ConsoleUI::readInt("\nSelect option [0-5]: ", 0, 5);
        if (choice == 0 || std::cin.eof()) {
            return;
        }

        switch (choice) {
            case 1: addStudent(); ConsoleUI::pauseScreen(); break;
            case 2: viewAndSearchStudents(); break;
            case 3: updateStudent(); ConsoleUI::pauseScreen(); break;
            case 4: deleteStudent(); ConsoleUI::pauseScreen(); break;
            case 5: importStudentsFromFile(); ConsoleUI::pauseScreen(); break;
        }
    }
}
