#ifndef RISK_ENGINE_H
#define RISK_ENGINE_H

/**
 * @file RiskEngine.h
 * @brief Declarations for Module 3.0: Hybrid AI Risk Scoring & Logistic Regression Engine.
 *
 * Defines the data structures (`AIParameters`, `RiskResult`, `ModelEvaluationMetrics`) and
 * the `RiskEngine` class, which combines:
 *   1. A configurable Weighted Deficit Model (S_weighted).
 *   2. A native C++17 Logistic Regression classifier (P_ML) trained with Batch Gradient Descent.
 *   3. Hybrid Risk Score fusion: R_final = 0.5 * S_weighted + 0.5 * P_ML.
 */

#include "Database.h"
#include <array>
#include <string>

/**
 * @brief Configurable model weights, Logistic Regression coefficients, and classification
 *        thresholds stored in the `ai_parameters` table (row `param_id = 1`).
 */
struct AIParameters {
    // Weights for the 5 normalized deficits in the Weighted Score model (recommended sum = 1.000)
    double wCgpa = 0.150; ///< Weight for CGPA deficit (d1)
    double wGpa  = 0.200; ///< Weight for latest GPA deficit (d2)
    double wLab  = 0.250; ///< Weight for lab assessment deficit (d3)
    double wCa   = 0.300; ///< Weight for continuous assessment deficit (d4)
    double wDrop = 0.100; ///< Weight for CGPA-to-GPA grade drop (d5)

    // Logistic Regression coefficients: z = beta0 + beta1*d1 + beta2*d2 + beta3*d3 + beta4*d4 + beta5*d5
    double beta0 = -2.5000; ///< Intercept (bias term)
    double beta1 =  1.2000; ///< Coefficient for d1 (CGPA deficit)
    double beta2 =  1.8000; ///< Coefficient for d2 (GPA deficit)
    double beta3 =  2.1000; ///< Coefficient for d3 (Lab deficit)
    double beta4 =  2.4000; ///< Coefficient for d4 (CA deficit)
    double beta5 =  1.5000; ///< Coefficient for d5 (Grade drop)

    // Hybrid risk tier cutoffs (on a 0-100 scale)
    double medThreshold  = 40.00; ///< R_final >= medThreshold -> MEDIUM RISK
    double highThreshold = 70.00; ///< R_final >= highThreshold -> HIGH RISK
};

/**
 * @brief Detailed output of evaluating a student's academic metrics through RiskEngine.
 */
struct RiskResult {
    double d1 = 0.0; ///< Normalized CGPA deficit in [0, 1]
    double d2 = 0.0; ///< Normalized GPA deficit in [0, 1]
    double d3 = 0.0; ///< Normalized Lab assessment deficit in [0, 1]
    double d4 = 0.0; ///< Normalized Continuous assessment deficit in [0, 1]
    double d5 = 0.0; ///< Normalized Grade drop trajectory max(0, CGPA - GPA)/4 in [0, 1]

    double weightedScore = 0.0; ///< S_weighted in [0, 100]
    double mlProbability = 0.0; ///< P_ML = sigmoid(z) * 100 in [0, 100]
    double finalScore    = 0.0; ///< Hybrid score R_final = 0.5*S_weighted + 0.5*P_ML in [0, 100]
    std::string riskLevel = "LOW"; ///< Tier classification: "LOW", "MEDIUM", or "HIGH"
};

/**
 * @brief Classification quality metrics computed over HISTORICAL labeled student records.
 */
struct ModelEvaluationMetrics {
    int totalSamples = 0; ///< Number of HISTORICAL records with non-null actual_outcome
    int tp = 0;           ///< True Positives  (actual = 1, predicted = 1)
    int tn = 0;           ///< True Negatives  (actual = 0, predicted = 0)
    int fp = 0;           ///< False Positives (actual = 0, predicted = 1)
    int fn = 0;           ///< False Negatives (actual = 1, predicted = 0)
    double bceLoss   = 0.0; ///< Mean Binary Cross-Entropy Log-Loss (lower is better)
    double accuracy  = 0.0; ///< (TP + TN) / N * 100%
    double precision = 0.0; ///< TP / (TP + FP) * 100%
    double recall    = 0.0; ///< TP / (TP + FN) * 100%
    double f1Score   = 0.0; ///< Harmonic mean of Precision and Recall
};

/**
 * @brief Module 3.0: AI Risk Score Calculation Engine.
 *
 * Combines configurable weighted academic deficits and a native C++17
 * Logistic Regression classifier trained via Batch Gradient Descent.
 */
class RiskEngine {
public:
    explicit RiskEngine(Database& db);

    /// Loads `ai_parameters` row #1 from MySQL (or inserts defaults if missing).
    AIParameters loadParameters();
    /// Persists parameter changes to MySQL using `INSERT ... ON DUPLICATE KEY UPDATE`.
    bool saveParameters(const AIParameters& params);
    /// Restores default weights, betas, and thresholds in the database.
    bool resetDefaultParameters();

    /// Converts raw CGPA, GPA, Lab%, and CA% into 5 normalized risk deficits in [0, 1].
    static std::array<double, 5> computeDeficits(double cgpa, double gpa, double lab, double ca);
    /// Computes full risk breakdown using caller-supplied parameters (avoids repeated DB reads in loops).
    RiskResult evaluate(double cgpa, double gpa, double lab, double ca, const AIParameters& params) const;
    /// Convenience overload that loads the latest parameters from MySQL before evaluating.
    RiskResult evaluate(double cgpa, double gpa, double lab, double ca);

    /// Trains Logistic Regression coefficients (beta_0..beta_5) on HISTORICAL records via Batch GD.
    bool trainLogisticRegression(double learningRate = 0.1, int epochs = 1000);
    /// Evaluates current beta coefficients against HISTORICAL records using a 0.5 probability cutoff.
    ModelEvaluationMetrics evaluateHistoricalModel(const AIParameters& params);
    /// Renders the confusion matrix and accuracy/precision/recall/F1/BCE metrics to stdout.
    void printModelEvaluation(const ModelEvaluationMetrics& metrics) const;
    /// Interactive read-only "What-If" simulator for testing hypothetical grade improvements.
    void runWhatIfSimulator();

    /// Re-evaluates and updates `risk_score` and `risk_level` for every ACTIVE student in MySQL.
    int recalculateAllActiveStudents();

    /// Displays current weights, Logistic Regression betas, and tier thresholds.
    void displayParameters(const AIParameters& params) const;
    /// Runs the Module 3.0 interactive submenu.
    void runParameterMenu();

private:
    Database& db_;

    /// Standard logistic sigmoid function: 1 / (1 + e^-z), clamped to avoid exp() overflow.
    static double sigmoid(double z);
    /// Restricts `val` to the closed interval [lo, hi].
    static double clamp(double val, double lo, double hi);
};

#endif // RISK_ENGINE_H
