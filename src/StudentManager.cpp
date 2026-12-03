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

namespace {

std::string stripQuotesAndWhitespace(const std::string& raw) {
    std::string s = ConsoleUI::trim(raw);
    if (s.size() >= 2 &&
        ((s.front() == '"' && s.back() == '"') ||
         (s.front() == '\'' && s.back() == '\''))) {
        s = ConsoleUI::trim(s.substr(1, s.size() - 2));
    }
    return s;
}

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

std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> fields;
    std::string current;
    bool inQuotes = false;

    for (std::size_t i = 0; i < line.size(); ++i) {
        char ch = line[i];
        if (inQuotes) {
            if (ch == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') {
                    current.push_back('"');
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                current.push_back(ch);
            }
        } else {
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

bool parseStudentImportRow(const std::vector<std::string>& cols,
                           StudentRecord& out,
                           std::string& errorMsg) {
    if (cols.size() < 7 || cols.size() > 9) {
        errorMsg = "Expected 7 to 9 columns, got " + std::to_string(cols.size());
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

    out.recordType = "ACTIVE";
    if (cols.size() >= 8 && !cols[7].empty()) {
        std::string rType = ConsoleUI::toUpper(cols[7]);
        if (rType != "ACTIVE" && rType != "HISTORICAL") {
            errorMsg = "Invalid record_type '" + cols[7] + "' (must be ACTIVE or HISTORICAL)";
            return false;
        }
        out.recordType = rType;
    }

    out.hasActualOutcome = false;
    out.actualOutcome = 0;
    if (out.recordType == "HISTORICAL") {
        if (cols.size() < 9 || !parseStrictInt(cols[8], 0, 1, out.actualOutcome)) {
            errorMsg = "HISTORICAL record requires actual_outcome (0 or 1) in column 9";
            return false;
        }
        out.hasActualOutcome = true;
    } else if (cols.size() == 9 && !cols[8].empty()) {
        std::string upperOutcome = ConsoleUI::toUpper(cols[8]);
        if (upperOutcome != "NULL" && upperOutcome != "NONE" && upperOutcome != "-") {
            errorMsg = "ACTIVE record should not have actual_outcome '" + cols[8] + "'";
            return false;
        }
    }

    return true;
}

bool writeSampleImportFile(const std::string& path) {
    std::ofstream out(path);
    if (!out.is_open()) {
        return false;
    }
    out << "# Student Batch Import Template (.txt or .csv)\n"
        << "# Delimiters supported: comma (,), pipe (|), semicolon (;), or tab\n"
        << "# Columns: matric_no, full_name, course, cgpa, gpa, lab_assessment, continuous_assess [, record_type, actual_outcome]\n"
        << "# Note: record_type defaults to ACTIVE. For HISTORICAL records, set actual_outcome to 0 (Safe) or 1 (Failed/Probation).\n"
        << "matric_no,full_name,course,cgpa,gpa,lab_assessment,continuous_assess,record_type,actual_outcome\n"
        << "B032410201,Nurul Iman Binti Zainal,BAXI,3.68,3.72,88.0,85.5,ACTIVE,\n"
        << "B032410202,Jason Lim Wei Jie,BITP,2.75,2.20,61.0,57.5,ACTIVE,\n"
        << "B032410203,Syahmi Hakim Bin Razali,BITS,1.82,1.40,37.0,34.5,ACTIVE,\n";
    return out.good();
}

} // namespace

StudentManager::StudentManager(Database& db, RiskEngine& engine)
    : db_(db), engine_(engine) {}

void StudentManager::setInterventionCallback(InterventionPromptFn cb) {
    onCreateIntervention_ = std::move(cb);
}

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
    if (row[11] != nullptr) {
        s.hasActualOutcome = true;
        s.actualOutcome = std::atoi(row[11]);
    }
    s.updatedAt = row[12] ? row[12] : "";
    return s;
}

std::vector<StudentRecord> StudentManager::fetchStudents(const std::string& whereClause,
                                                         const std::string& orderBy) {
    std::vector<StudentRecord> list;
    std::ostringstream sql;
    sql << "SELECT student_id, matric_no, full_name, course, cgpa, gpa, "
           "lab_assessment, continuous_assess, risk_score, risk_level, "
           "record_type, actual_outcome, updated_at "
           "FROM students ";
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
        where << "student_id = " << trimmed << " OR UPPER(matric_no) = UPPER('"
              << db_.escapeString(trimmed) << "')";
    } else {
        where << "UPPER(matric_no) = UPPER('" << db_.escapeString(trimmed) << "')";
    }

    auto rows = fetchStudents(where.str(), "student_id ASC");
    if (rows.empty()) {
        return std::nullopt;
    }
    return rows.front();
}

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
              << std::setw(28) << "Full Name"
              << std::setw(7)  << "Course"
              << std::right
              << std::setw(6)  << "CGPA"
              << std::setw(6)  << "GPA"
              << std::setw(7)  << "Lab%"
              << std::setw(7)  << "CA%"
              << std::setw(8)  << "Score"
              << "  " << std::left << std::setw(14) << "Risk Badge"
              << "Type"
              << ConsoleUI::RESET << "\n"
              << std::string(109, '-') << "\n";

    std::cout << std::fixed;
    for (const auto& s : rows) {
        std::cout << std::left
                  << std::setw(4)  << s.studentId
                  << std::setw(12) << s.matricNo
                  << std::setw(28) << ConsoleUI::truncateText(s.fullName, 26)
                  << std::setw(7)  << s.course
                  << std::right
                  << std::setw(6)  << std::setprecision(2) << s.cgpa
                  << std::setw(6)  << std::setprecision(2) << s.gpa
                  << std::setw(7)  << std::setprecision(1) << s.labAssessment
                  << std::setw(7)  << std::setprecision(1) << s.continuousAssess
                  << std::setw(8)  << std::setprecision(2) << s.riskScore
                  << "  " << ConsoleUI::riskBadge(s.riskLevel);

        // Pad visually after ANSI badge so Type column aligns cleanly
        std::size_t badgeLen = (s.riskLevel == "MEDIUM") ? 13 :
                               (s.riskLevel == "HIGH")   ? 11 : 10;
        if (badgeLen < 15) {
            std::cout << std::string(15 - badgeLen, ' ');
        }
        std::cout << s.recordType << "\n";
    }
    std::cout << std::string(109, '-') << "\n"
              << "  Total records: " << rows.size() << "\n";
}

void StudentManager::printStudentDetails(const StudentRecord& s, const RiskResult* breakdown) {
    ConsoleUI::printSubHeader("Student Profile & Risk Assessment");
    std::cout << std::fixed << std::setprecision(2)
              << "  Student ID            : " << s.studentId << "\n"
              << "  Matric No             : " << s.matricNo << "\n"
              << "  Full Name             : " << s.fullName << "\n"
              << "  Course                : " << s.course << "\n"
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

void StudentManager::addStudent() {
    ConsoleUI::printSubHeader("2.1 Add Student & Academic Assessment Marks");

    std::string matric = ConsoleUI::toUpper(ConsoleUI::readLine("  Matric No (e.g. B032410200): "));
    if (matric.empty() && std::cin.eof()) return;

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

    if (recordType == "HISTORICAL") {
        actualOutcome = ConsoleUI::readInt("  Actual Outcome (0 = Safe/Passed, 1 = Failed/Probation): ", 0, 1);
        outcomeSql = std::to_string(actualOutcome);
        hasOutcome = true;
    }

    RiskResult eval = engine_.evaluate(cgpa, gpa, lab, ca);

    std::ostringstream sql;
    sql << std::fixed << std::setprecision(2)
        << "INSERT INTO students "
           "(matric_no, full_name, course, cgpa, gpa, lab_assessment, continuous_assess, "
           "risk_score, risk_level, record_type, actual_outcome) VALUES ('"
        << db_.escapeString(matric) << "', '"
        << db_.escapeString(fullName) << "', '"
        << db_.escapeString(course) << "', "
        << cgpa << ", " << gpa << ", " << lab << ", " << ca << ", "
        << eval.finalScore << ", '" << db_.escapeString(eval.riskLevel) << "', '"
        << recordType << "', " << outcomeSql << ")";

    if (!db_.execute(sql.str())) {
        std::cout << ConsoleUI::RED << "  Failed to add student: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
        return;
    }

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

    std::cout << ConsoleUI::GREEN << "\n  [OK] Student record saved successfully!\n"
              << ConsoleUI::RESET;
    printStudentDetails(created, &eval);
    promptInterventionIfFlagged(created);
}

void StudentManager::importStudentsFromFile() {
    ConsoleUI::printSubHeader("2.5 Batch Import Students from File (.txt / .csv)");
    std::cout << "  Accepted delimiters : comma (,), pipe (|), semicolon (;), or tab\n"
              << "  Required columns    : matric_no, full_name, course, cgpa, gpa, lab_%, ca_%\n"
              << "  Optional columns    : record_type (ACTIVE/HISTORICAL), actual_outcome (0/1)\n"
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

    AIParameters params = engine_.loadParameters();

    struct ParseError {
        int lineNum;
        std::string message;
    };

    std::vector<StudentRecord> parsedRecords;
    std::vector<ParseError> errors;
    std::unordered_set<std::string> seenMatricsInFile;

    std::string line;
    int lineNum = 0;
    bool checkedHeader = false;

    while (std::getline(in, line)) {
        ++lineNum;
        if (lineNum == 1 && line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }

        std::string trimmed = ConsoleUI::trim(line);
        if (trimmed.empty() || trimmed[0] == '#' ||
            (trimmed.size() >= 2 && trimmed[0] == '/' && trimmed[1] == '/')) {
            continue;
        }

        std::vector<std::string> cols = parseDelimitedRecord(line);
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

        if (!seenMatricsInFile.insert(rec.matricNo).second) {
            errors.push_back({lineNum, "Duplicate matric_no '" + rec.matricNo + "' inside file (skipped)"});
            continue;
        }

        RiskResult eval = engine_.evaluate(rec.cgpa, rec.gpa, rec.labAssessment,
                                           rec.continuousAssess, params);
        rec.riskScore = eval.finalScore;
        rec.riskLevel = eval.riskLevel;
        parsedRecords.push_back(std::move(rec));
    }
    in.close();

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

    if (!db_.execute("START TRANSACTION")) {
        std::cout << ConsoleUI::RED << "  Could not start database transaction: "
                  << db_.lastError() << "\n" << ConsoleUI::RESET;
        return;
    }

    int inserted = 0;
    int updated = 0;
    int skippedExisting = 0;

    for (const auto& rec : parsedRecords) {
        bool exists = existingMatrics.count(rec.matricNo) > 0;
        if (exists && !updateExisting) {
            ++skippedExisting;
            continue;
        }

        std::string outcomeSql = (rec.recordType == "HISTORICAL" && rec.hasActualOutcome)
                                     ? std::to_string(rec.actualOutcome)
                                     : "NULL";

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
                << "actual_outcome = " << outcomeSql << " "
                << "WHERE UPPER(matric_no) = '" << db_.escapeString(rec.matricNo) << "'";
        } else {
            sql << "INSERT INTO students "
                   "(matric_no, full_name, course, cgpa, gpa, lab_assessment, continuous_assess, "
                   "risk_score, risk_level, record_type, actual_outcome) VALUES ('"
                << db_.escapeString(rec.matricNo) << "', '"
                << db_.escapeString(rec.fullName) << "', '"
                << db_.escapeString(rec.course) << "', "
                << rec.cgpa << ", " << rec.gpa << ", "
                << rec.labAssessment << ", " << rec.continuousAssess << ", "
                << rec.riskScore << ", '" << db_.escapeString(rec.riskLevel) << "', '"
                << rec.recordType << "', " << outcomeSql << ")";
        }

        if (!db_.execute(sql.str())) {
            std::string err = db_.lastError();
            db_.execute("ROLLBACK");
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

void StudentManager::viewAndSearchStudents() {
    ConsoleUI::printSubHeader("2.2 View / Search Student Records");
    std::cout << "  [1] View All ACTIVE Students (Sorted by Risk Score)\n"
              << "  [2] Filter ACTIVE Students by Risk Tier (LOW / MEDIUM / HIGH)\n"
              << "  [3] Search by Matric No or Name\n"
              << "  [4] View HISTORICAL Training Dataset\n"
              << "  [0] Back\n";

    int choice = ConsoleUI::readInt("\nSelect view option [0-4]: ", 0, 4);
    if (choice == 0 || std::cin.eof()) return;

    if (choice == 1) {
        printStudentTable(fetchStudents("record_type = 'ACTIVE'"));
    } else if (choice == 2) {
        std::cout << "  [1] HIGH RISK   [2] MEDIUM RISK   [3] LOW RISK\n";
        int tier = ConsoleUI::readInt("  Choose risk tier [1-3]: ", 1, 3);
        std::string lvl = (tier == 1) ? "HIGH" : (tier == 2) ? "MEDIUM" : "LOW";
        printStudentTable(fetchStudents("record_type = 'ACTIVE' AND risk_level = '" + lvl + "'"));
    } else if (choice == 3) {
        std::string term = ConsoleUI::readLine("  Enter Matric No or partial Name: ");
        std::string esc = db_.escapeString(term);
        auto results = fetchStudents("UPPER(matric_no) LIKE UPPER('%" + esc + "%') OR "
                                     "UPPER(full_name) LIKE UPPER('%" + esc + "%')");
        printStudentTable(results);
        if (results.size() == 1) {
            RiskResult breakdown = engine_.evaluate(results[0].cgpa, results[0].gpa,
                                                    results[0].labAssessment,
                                                    results[0].continuousAssess);
            printStudentDetails(results[0], &breakdown);
        }
    } else if (choice == 4) {
        printStudentTable(fetchStudents("record_type = 'HISTORICAL'", "student_id ASC"));
    }
}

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
        << "risk_level = '" << db_.escapeString(s.riskLevel) << "' "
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
            case 1: addStudent(); break;
            case 2: viewAndSearchStudents(); break;
            case 3: updateStudent(); break;
            case 4: deleteStudent(); break;
            case 5: importStudentsFromFile(); break;
        }
        ConsoleUI::pauseScreen();
    }
}
