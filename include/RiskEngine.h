#ifndef RISK_ENGINE_H
#define RISK_ENGINE_H

#include "Database.h"
#include <array>
#include <string>

struct AIParameters {
    double wCgpa = 0.150;
    double wGpa  = 0.200;
    double wLab  = 0.250;
    double wCa   = 0.300;
    double wDrop = 0.100;

    double beta0 = -2.5000;
    double beta1 =  1.2000;
    double beta2 =  1.8000;
    double beta3 =  2.1000;
    double beta4 =  2.4000;
    double beta5 =  1.5000;

    double medThreshold  = 40.00;
    double highThreshold = 70.00;
};

struct RiskResult {
    double d1 = 0.0; // CGPA deficit
    double d2 = 0.0; // GPA deficit
    double d3 = 0.0; // Lab assessment deficit
    double d4 = 0.0; // Continuous assessment deficit
    double d5 = 0.0; // Grade drop trajectory (CGPA - GPA)

    double weightedScore = 0.0; // S_weighted in [0, 100]
    double mlProbability = 0.0; // P_ML in [0, 100]
    double finalScore    = 0.0; // R_final in [0, 100]
    std::string riskLevel = "LOW";
};

struct ModelEvaluationMetrics {
    int totalSamples = 0;
    int tp = 0;
    int tn = 0;
    int fp = 0;
    int fn = 0;
    double bceLoss   = 0.0;
    double accuracy  = 0.0;
    double precision = 0.0;
    double recall    = 0.0;
    double f1Score   = 0.0;
};

/**
 * Module 3.0: AI Risk Score Calculation Engine.
 * Combines configurable weighted academic deficits and a native C++17
 * Logistic Regression classifier trained via Batch Gradient Descent.
 */
class RiskEngine {
public:
    explicit RiskEngine(Database& db);

    AIParameters loadParameters();
    bool saveParameters(const AIParameters& params);
    bool resetDefaultParameters();

    static std::array<double, 5> computeDeficits(double cgpa, double gpa, double lab, double ca);
    RiskResult evaluate(double cgpa, double gpa, double lab, double ca, const AIParameters& params) const;
    RiskResult evaluate(double cgpa, double gpa, double lab, double ca);

    bool trainLogisticRegression(double learningRate = 0.1, int epochs = 1000);
    ModelEvaluationMetrics evaluateHistoricalModel(const AIParameters& params);
    void printModelEvaluation(const ModelEvaluationMetrics& metrics) const;
    void runWhatIfSimulator();

    int recalculateAllActiveStudents();

    void displayParameters(const AIParameters& params) const;
    void runParameterMenu();

private:
    Database& db_;

    static double sigmoid(double z);
    static double clamp(double val, double lo, double hi);
};

#endif // RISK_ENGINE_H
