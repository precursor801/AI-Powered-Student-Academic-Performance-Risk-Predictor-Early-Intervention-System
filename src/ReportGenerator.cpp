/**
 * @file ReportGenerator.cpp
 * @brief Implementation of Module 5.0: Analytical Report & CSV Export Generator.
 *
 * Uses SQL aggregate queries (`COUNT`, `SUM(CASE ...)`, `AVG`, `GROUP BY`) to compute
 * real-time cohort analytics, renders proportional ASCII bar charts in the console,
 * and exports Excel-friendly UTF-8 CSV files with RFC 4180 quoting.
 */

#include "ReportGenerator.h"
#include "ConsoleUtils.h"

#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

ReportGenerator::ReportGenerator(Database& db) : db_(db) {}

/**
 * @brief Escapes a single cell value according to RFC 4180 CSV rules.
 *
 * If the field contains a comma, double quote, or newline, the entire field is
 * wrapped in `"..."` and any internal `"` is doubled (`""`) so Excel parses it safely.
 */
std::string ReportGenerator::csvEscape(const std::string& field) {
    bool needsQuotes = field.find_first_of(",\"\n\r") != std::string::npos;
    if (!needsQuotes) {
        return field;
    }
    std::string out = "\"";
    for (char ch : field) {
        if (ch == '"') {
            out += "\"\"";
        } else {
            out += ch;
        }
    }
    out += "\"";
    return out;
}

/**
 * @brief Prints one horizontal ASCII bar row scaled to `MAX_BAR_WIDTH` (40 characters).
 *        Guarantees at least 1 '#' block whenever `count > 0` so non-zero categories stay visible.
 */
void ReportGenerator::printBarLine(const std::string& label,
                                   int count,
                                   int total,
                                   const std::string& colorCode) {
    constexpr int MAX_BAR_WIDTH = 40;
    double pct = (total > 0) ? (static_cast<double>(count) * 100.0 / total) : 0.0;
    // `+ 0.5` performs standard round-to-nearest-integer on non-negative values
    int barLen = (total > 0) ? static_cast<int>((static_cast<double>(count) / total) * MAX_BAR_WIDTH + 0.5) : 0;
    if (count > 0 && barLen == 0) {
        barLen = 1;
    }

    std::cout << "  " << std::left << std::setw(14) << label << " | "
              << colorCode << std::string(static_cast<std::size_t>(barLen), '#')
              << ConsoleUI::RESET
              << std::string(static_cast<std::size_t>(MAX_BAR_WIDTH - barLen), ' ')
              << " | " << std::right << std::setw(3) << count
              << " (" << std::fixed << std::setprecision(1) << std::setw(5) << pct << "%)\n";
}

/**
 * @brief 5.1 Displays a comprehensive cohort analytics dashboard:
 *   1. Cohort-wide averages (CGPA, GPA, Lab%, CA%, Mean Hybrid Risk Score)
 *   2. ASCII bar chart of LOW / MEDIUM / HIGH risk tier counts
 *   3. Programme (`course`) breakdown sorted by highest average risk score
 *   4. Intervention status summary (OPEN / IN_PROGRESS / RESOLVED)
 *   5. Top 5 highest-risk ACTIVE students
 */
void ReportGenerator::displayCohortSummaryAndCharts() {
    ConsoleUI::printSubHeader("5.1 Active Cohort Risk Distribution & Analytics");

    // Aggregate counts & means for the ACTIVE cohort in a single SQL round-trip
    const std::string summarySql =
        "SELECT "
        "COUNT(*) AS total, "
        "SUM(CASE WHEN risk_level = 'LOW' THEN 1 ELSE 0 END) AS low_cnt, "
        "SUM(CASE WHEN risk_level = 'MEDIUM' THEN 1 ELSE 0 END) AS med_cnt, "
        "SUM(CASE WHEN risk_level = 'HIGH' THEN 1 ELSE 0 END) AS high_cnt, "
        "AVG(cgpa), AVG(gpa), AVG(lab_assessment), AVG(continuous_assess), AVG(risk_score) "
        "FROM students WHERE record_type = 'ACTIVE'";

    MysqlResult res = db_.query(summarySql);
    if (!res.valid()) {
        std::cout << ConsoleUI::RED << "  Failed to generate summary: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
        return;
    }

    MYSQL_ROW row = res.fetchRow();
    int total = (row && row[0]) ? std::atoi(row[0]) : 0;
    if (total == 0) {
        std::cout << ConsoleUI::YELLOW << "  No ACTIVE student records available for reporting.\n"
                  << ConsoleUI::RESET;
        return;
    }

    int lowCnt   = row[1] ? std::atoi(row[1]) : 0;
    int medCnt   = row[2] ? std::atoi(row[2]) : 0;
    int highCnt  = row[3] ? std::atoi(row[3]) : 0;
    double avgCgpa = row[4] ? std::atof(row[4]) : 0.0;
    double avgGpa  = row[5] ? std::atof(row[5]) : 0.0;
    double avgLab  = row[6] ? std::atof(row[6]) : 0.0;
    double avgCa   = row[7] ? std::atof(row[7]) : 0.0;
    double avgRisk = row[8] ? std::atof(row[8]) : 0.0;

    std::cout << std::fixed << std::setprecision(2)
              << "  Active Cohort Size      : " << total << " students\n"
              << "  Average CGPA / GPA      : " << avgCgpa << " / " << avgGpa << " (out of 4.00)\n"
              << "  Average Lab / CA Marks  : " << avgLab  << "% / " << avgCa << "%\n"
              << "  Mean Hybrid Risk Score  : " << avgRisk << " / 100.00\n\n";

    std::cout << ConsoleUI::BOLD << "  Cohort Risk Tier Distribution (ASCII Chart):\n" << ConsoleUI::RESET;
    printBarLine("LOW RISK",    lowCnt,  total, ConsoleUI::GREEN);
    printBarLine("MEDIUM RISK", medCnt,  total, ConsoleUI::YELLOW);
    printBarLine("HIGH RISK",   highCnt, total, ConsoleUI::RED);

    // Breakdown grouped by academic programme (e.g., BAXI, BAXZ, BITP, BITS)
    const std::string courseSql =
        "SELECT course, COUNT(*), "
        "SUM(CASE WHEN risk_level = 'HIGH' THEN 1 ELSE 0 END), "
        "AVG(cgpa), AVG(risk_score) "
        "FROM students WHERE record_type = 'ACTIVE' "
        "GROUP BY course ORDER BY AVG(risk_score) DESC";

    MysqlResult cRes = db_.query(courseSql);
    if (cRes.valid() && cRes.numRows() > 0) {
        std::cout << "\n" << ConsoleUI::BOLD << "  Breakdown by Programme:\n" << ConsoleUI::RESET
                  << "  " << std::left
                  << std::setw(10) << "Course"
                  << std::right
                  << std::setw(10) << "Students"
                  << std::setw(12) << "High Risk"
                  << std::setw(12) << "Avg CGPA"
                  << std::setw(14) << "Avg RiskScore" << "\n"
                  << "  " << std::string(58, '-') << "\n";
        MYSQL_ROW cRow;
        while ((cRow = cRes.fetchRow()) != nullptr) {
            std::cout << "  " << std::left << std::setw(10) << (cRow[0] ? cRow[0] : "")
                      << std::right
                      << std::setw(10) << (cRow[1] ? cRow[1] : "0")
                      << std::setw(12) << (cRow[2] ? cRow[2] : "0")
                      << std::setw(12) << std::setprecision(2) << (cRow[3] ? std::atof(cRow[3]) : 0.0)
                      << std::setw(14) << std::setprecision(2) << (cRow[4] ? std::atof(cRow[4]) : 0.0)
                      << "\n";
        }
    }

    // Breakdown grouped by assigned Academic Advisor (with Unassigned placed last)
    const std::string advisorSql =
        "SELECT COALESCE(u.full_name, 'Unassigned') AS advisor_name, COUNT(*), "
        "SUM(CASE WHEN s.risk_level = 'HIGH' THEN 1 ELSE 0 END), "
        "SUM(CASE WHEN s.risk_level = 'MEDIUM' THEN 1 ELSE 0 END), "
        "AVG(s.risk_score) "
        "FROM students s "
        "LEFT JOIN users u ON s.advisor_id = u.user_id "
        "WHERE s.record_type = 'ACTIVE' "
        "GROUP BY s.advisor_id, u.full_name "
        "ORDER BY CASE WHEN s.advisor_id IS NULL THEN 1 ELSE 0 END ASC, u.full_name ASC";

    MysqlResult aRes = db_.query(advisorSql);
    if (aRes.valid() && aRes.numRows() > 0) {
        std::cout << "\n" << ConsoleUI::BOLD << "  Breakdown by Academic Advisor:\n" << ConsoleUI::RESET
                  << "  " << std::left
                  << std::setw(36) << "Academic Advisor"
                  << std::right
                  << std::setw(10) << "Advisees"
                  << std::setw(11) << "High Risk"
                  << std::setw(11) << "Med Risk"
                  << std::setw(14) << "Avg RiskScore" << "\n"
                  << "  " << std::string(82, '-') << "\n";
        MYSQL_ROW aRow;
        while ((aRow = aRes.fetchRow()) != nullptr) {
            std::cout << "  " << std::left << std::setw(36)
                      << ConsoleUI::truncateText(aRow[0] ? aRow[0] : "Unassigned", 34)
                      << std::right
                      << std::setw(10) << (aRow[1] ? aRow[1] : "0")
                      << std::setw(11) << (aRow[2] ? aRow[2] : "0")
                      << std::setw(11) << (aRow[3] ? aRow[3] : "0")
                      << std::setw(14) << std::setprecision(2) << (aRow[4] ? std::atof(aRow[4]) : 0.0)
                      << "\n";
        }
    }

    // Aggregate intervention case counts across all statuses
    const std::string intSql =
        "SELECT "
        "COUNT(*), "
        "SUM(CASE WHEN status = 'OPEN' THEN 1 ELSE 0 END), "
        "SUM(CASE WHEN status = 'IN_PROGRESS' THEN 1 ELSE 0 END), "
        "SUM(CASE WHEN status = 'RESOLVED' THEN 1 ELSE 0 END) "
        "FROM interventions";
    MysqlResult iRes = db_.query(intSql);
    if (iRes.valid()) {
        MYSQL_ROW iRow = iRes.fetchRow();
        if (iRow) {
            int iTotal = iRow[0] ? std::atoi(iRow[0]) : 0;
            int iOpen  = iRow[1] ? std::atoi(iRow[1]) : 0;
            int iProg  = iRow[2] ? std::atoi(iRow[2]) : 0;
            int iResv  = iRow[3] ? std::atoi(iRow[3]) : 0;
            std::cout << "\n" << ConsoleUI::BOLD << "  Early Intervention Case Summary ("
                      << iTotal << " total):\n" << ConsoleUI::RESET;
            printBarLine("OPEN",        iOpen, iTotal, ConsoleUI::RED);
            printBarLine("IN_PROGRESS", iProg, iTotal, ConsoleUI::YELLOW);
            printBarLine("RESOLVED",    iResv, iTotal, ConsoleUI::GREEN);
        }
    }

    // Spotlight the top 5 highest-risk ACTIVE students requiring immediate attention
    const std::string topSql =
        "SELECT matric_no, full_name, course, cgpa, gpa, risk_score, risk_level "
        "FROM students WHERE record_type = 'ACTIVE' "
        "ORDER BY risk_score DESC LIMIT 5";
    MysqlResult tRes = db_.query(topSql);
    if (tRes.valid() && tRes.numRows() > 0) {
        std::cout << "\n" << ConsoleUI::BOLD << "  Top 5 Highest-Risk Active Students:\n"
                  << ConsoleUI::RESET;
        MYSQL_ROW tRow;
        while ((tRow = tRes.fetchRow()) != nullptr) {
            std::string lvl = tRow[6] ? tRow[6] : "LOW";
            std::cout << "   - " << std::left << std::setw(11) << (tRow[0] ? tRow[0] : "")
                      << std::setw(30) << ConsoleUI::truncateText(tRow[1] ? tRow[1] : "", 28)
                      << " (" << (tRow[2] ? tRow[2] : "") << ")  "
                      << "CGPA:" << std::setprecision(2) << (tRow[3] ? std::atof(tRow[3]) : 0.0)
                      << "  GPA:" << (tRow[4] ? std::atof(tRow[4]) : 0.0)
                      << "  Score:" << std::setw(6) << std::right << (tRow[5] ? std::atof(tRow[5]) : 0.0)
                      << "  " << ConsoleUI::riskBadge(lvl) << "\n";
        }
    }
}

/**
 * @brief 5.2 Exports all ACTIVE students paired with their single most recent
 *        intervention case (if any) to a UTF-8 CSV file ready for Microsoft Excel.
 */
void ReportGenerator::exportCohortReportCsv() {
    ConsoleUI::printSubHeader("5.2 Export Full Cohort & Intervention Report to CSV");

    std::string filename = ConsoleUI::readLine(
        "  Output CSV filename [academic_risk_report.csv]: ", true);
    if (filename.empty()) {
        filename = "academic_risk_report.csv";
    }
    // Automatically append .csv if the user omitted the extension
    if (filename.size() < 4 || filename.substr(filename.size() - 4) != ".csv") {
        filename += ".csv";
    }

    // Correlated subquery selects at most one (the latest) intervention_id per student
    // so students with multiple counseling sessions aren't duplicated in the CSV export.
    const std::string sql =
        "SELECT s.student_id, s.matric_no, s.full_name, s.course, "
        "COALESCE(u.full_name, 'Unassigned') AS academic_advisor, "
        "s.cgpa, s.gpa, s.lab_assessment, s.continuous_assess, "
        "s.risk_score, s.risk_level, s.record_type, "
        "COALESCE(i.status, 'NONE') AS latest_intervention_status, "
        "COALESCE(i.advisor_name, '') AS advisor_name, "
        "COALESCE(i.action_plan, '') AS action_plan, "
        "COALESCE(i.counseling_notes, '') AS counseling_notes "
        "FROM students s "
        "LEFT JOIN users u ON s.advisor_id = u.user_id "
        "LEFT JOIN interventions i ON i.intervention_id = ("
        "  SELECT i2.intervention_id FROM interventions i2 "
        "  WHERE i2.student_id = s.student_id "
        "  ORDER BY i2.updated_at DESC, i2.intervention_id DESC LIMIT 1"
        ") "
        "WHERE s.record_type = 'ACTIVE' "
        "ORDER BY s.risk_score DESC, s.matric_no ASC";

    MysqlResult res = db_.query(sql);
    if (!res.valid()) {
        std::cout << ConsoleUI::RED << "  Failed to query export data: " << db_.lastError()
                  << "\n" << ConsoleUI::RESET;
        return;
    }

    // Open in binary mode so exact UTF-8 BOM bytes and CRLF (\r\n) line endings are preserved
    std::ofstream out(filename, std::ios::binary);
    if (!out.is_open()) {
        std::cout << ConsoleUI::RED << "  Could not open '" << filename
                  << "' for writing.\n" << ConsoleUI::RESET;
        return;
    }

    // Write UTF-8 BOM (0xEF 0xBB 0xBF) so Microsoft Excel auto-detects UTF-8 encoding cleanly
    out << "\xEF\xBB\xBF";
    out << "Student_ID,Matric_No,Full_Name,Course,Academic_Advisor,CGPA,Latest_GPA,Lab_Assessment_Pct,"
           "Continuous_Assessment_Pct,Hybrid_Risk_Score,Risk_Level,Record_Type,"
           "Latest_Intervention_Status,Intervention_Advisor,Action_Plan,Counseling_Notes\r\n";

    int exported = 0;
    MYSQL_ROW row;
    while ((row = res.fetchRow()) != nullptr) {
        for (int col = 0; col < 16; ++col) {
            if (col > 0) out << ",";
            std::string val = row[col] ? row[col] : "";
            out << csvEscape(val);
        }
        out << "\r\n";
        ++exported;
    }
    out.close();

    std::cout << ConsoleUI::GREEN << "\n  [OK] Exported " << exported
              << " active cohort records to '" << filename << "'.\n"
              << ConsoleUI::RESET;
}

/**
 * @brief Runs the interactive Module 5.0 submenu loop.
 */
void ReportGenerator::runMenu() {
    while (true) {
        ConsoleUI::printHeader("MODULE 5.0 - ANALYTICAL REPORT & CSV EXPORT GENERATOR");
        std::cout << "  [1] Display Cohort Risk Summary & ASCII Bar Chart\n"
                  << "  [2] Export Full Cohort & Intervention Report to CSV (Excel-Ready)\n"
                  << "  [0] Back to Main Menu\n";

        int choice = ConsoleUI::readInt("\nSelect option [0-2]: ", 0, 2);
        if (choice == 0 || std::cin.eof()) {
            return;
        }

        switch (choice) {
            case 1: displayCohortSummaryAndCharts(); break;
            case 2: exportCohortReportCsv(); break;
        }
        ConsoleUI::pauseScreen();
    }
}
