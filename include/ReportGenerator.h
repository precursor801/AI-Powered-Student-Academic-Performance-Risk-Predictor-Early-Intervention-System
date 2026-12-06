#ifndef REPORT_GENERATOR_H
#define REPORT_GENERATOR_H

/**
 * @file ReportGenerator.h
 * @brief Declarations for Module 5.0: Analytical Report & CSV Export Generator.
 */

#include "Database.h"
#include <string>

/**
 * @brief Module 5.0: Analytical Report & Export Generator.
 *
 * Provides terminal cohort analytics (averages, programme breakdowns, ASCII bar charts,
 * top-5 highest-risk students) and Excel-compatible UTF-8 BOM CSV export.
 */
class ReportGenerator {
public:
    explicit ReportGenerator(Database& db);

    /// Runs the Module 5.0 interactive submenu.
    void runMenu();

    /// 5.1 Queries MySQL aggregates and renders terminal statistics and ASCII bar charts.
    void displayCohortSummaryAndCharts();
    /// 5.2 Exports active cohort records joined with their latest intervention to a CSV file.
    void exportCohortReportCsv();

private:
    Database& db_;

    /// Applies RFC 4180 CSV escaping (wraps fields with commas/quotes/newlines and doubles quotes).
    static std::string csvEscape(const std::string& field);
    /// Renders a single labeled, color-coded '#' bar proportional to `count / total`.
    static void printBarLine(const std::string& label,
                             int count,
                             int total,
                             const std::string& colorCode);
};

#endif // REPORT_GENERATOR_H
