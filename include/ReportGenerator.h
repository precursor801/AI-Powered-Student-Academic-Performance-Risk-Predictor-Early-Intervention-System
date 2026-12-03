#ifndef REPORT_GENERATOR_H
#define REPORT_GENERATOR_H

#include "Database.h"
#include <string>

/**
 * Module 5.0: Analytical Report & Export Generator.
 * Provides terminal cohort analytics with ASCII bar charts and Excel-ready CSV export.
 */
class ReportGenerator {
public:
    explicit ReportGenerator(Database& db);

    void runMenu();

    void displayCohortSummaryAndCharts();
    void exportCohortReportCsv();

private:
    Database& db_;

    static std::string csvEscape(const std::string& field);
    static void printBarLine(const std::string& label,
                             int count,
                             int total,
                             const std::string& colorCode);
};

#endif // REPORT_GENERATOR_H
