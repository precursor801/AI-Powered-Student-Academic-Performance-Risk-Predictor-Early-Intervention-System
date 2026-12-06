/**
 * @file RiskEngine.cpp
 * @brief Implementation of Module 3.0: Hybrid AI Risk Scoring & Native C++17 Logistic Regression Engine.
 *
 * How the Hybrid Risk Model works:
 *   1. Feature Extraction (`computeDeficits`):
 *      Converts raw academic marks (CGPA, GPA, Lab%, CA%) into 5 normalized risk deficits
 *      in the range [0.0, 1.0], where 0.0 = zero risk (perfect score) and 1.0 = maximum risk:
 *        - d1 = 1 - CGPA / 4.0          (cumulative academic deficit)
 *        - d2 = 1 - GPA / 4.0           (current semester deficit)
 *        - d3 = 1 - Lab / 100.0         (practical/lab deficit)
 *        - d4 = 1 - CA / 100.0          (continuous assessment deficit)
 *        - d5 = max(0, (CGPA - GPA)/4.0) (sudden semester-over-semester GPA drop)
 *
 *   2. Weighted Score (S_weighted in [0, 100]):
 *      S_weighted = (w_cgpa*d1 + w_gpa*d2 + w_lab*d3 + w_ca*d4 + w_drop*d5) * 100
 *
 *   3. Logistic Regression Probability (P_ML in [0, 100]):
 *      z = beta_0 + beta_1*d1 + beta_2*d2 + beta_3*d3 + beta_4*d4 + beta_5*d5
 *      P_ML = sigmoid(z) * 100, where sigmoid(z) = 1 / (1 + e^-z)
 *
 *   4. Hybrid Fusion & Risk Tiering:
 *      R_final = 0.5 * S_weighted + 0.5 * P_ML
 *      Classified as HIGH (>= highThreshold), MEDIUM (>= medThreshold), or LOW.
 *
 *   5. Native ML Training (`trainLogisticRegression`):
 *      Uses Batch Gradient Descent over labeled HISTORICAL records (`actual_outcome` 0 or 1)
 *      to minimize Binary Cross-Entropy (BCE) log-loss and learn optimal beta_0..beta_5.
 */

#include "RiskEngine.h"
#include "ConsoleUtils.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <vector>

RiskEngine::RiskEngine(Database& db) : db_(db) {}

/**
 * @brief Clamps `val` so it stays within [lo, hi].
 *        Prevents out-of-range inputs or numerical overflow/underflow.
 */
double RiskEngine::clamp(double val, double lo, double hi) {
    return std::max(lo, std::min(val, hi));
}

/**
 * @brief Logistic sigmoid activation function: sigma(z) = 1 / (1 + exp(-z)).
 *
 * Maps any real-valued linear combination `z` into a probability in (0, 1).
 * Clamps `z` to [-500, 500] before calling `std::exp` so extreme inputs never
 * produce `inf` or `NaN` in IEEE-754 double precision.
 */
double RiskEngine::sigmoid(double z) {
    double clamped = clamp(z, -500.0, 500.0);
    return 1.0 / (1.0 + std::exp(-clamped));
}

/**
 * @brief Transforms raw student grades into 5 normalized risk deficit features [d1..d5].
 *
 * Each feature lies in [0.0, 1.0]:
 *   - Higher grades -> lower deficit -> lower risk.
 *   - `d5` only penalizes a *drop* (CGPA > GPA); if GPA improved above CGPA, `d5` is 0.
 */
std::array<double, 5> RiskEngine::computeDeficits(double cgpa, double gpa, double lab, double ca) {
    double d1 = clamp(1.0 - (cgpa / 4.0), 0.0, 1.0);
    double d2 = clamp(1.0 - (gpa / 4.0), 0.0, 1.0);
    double d3 = clamp(1.0 - (lab / 100.0), 0.0, 1.0);
    double d4 = clamp(1.0 - (ca / 100.0), 0.0, 1.0);
    double d5 = clamp(std::max(0.0, (cgpa - gpa) / 4.0), 0.0, 1.0);
    return {d1, d2, d3, d4, d5};
}

/**
 * @brief Loads the singleton parameter row (`param_id = 1`) from `ai_parameters`.
 *        Falls back to struct defaults (and seeds the row if the table is empty).
 */
AIParameters RiskEngine::loadParameters() {
    AIParameters params;
    const std::string sql =
        "SELECT w_cgpa, w_gpa, w_lab, w_ca, w_drop, "
        "beta_0, beta_1, beta_2, beta_3, beta_4, beta_5, "
        "med_threshold, high_threshold "
        "FROM ai_parameters WHERE param_id = 1 LIMIT 1";

    MysqlResult res = db_.query(sql);
    if (!res.valid()) {
        std::cerr << ConsoleUI::YELLOW
                  << "Warning: Could not load ai_parameters (" << db_.lastError()
                  << "). Using built-in defaults.\n" << ConsoleUI::RESET;
        return params;
    }

    MYSQL_ROW row = res.fetchRow();
    if (row == nullptr) {
        // Ensure param_id = 1 exists if table was empty
        saveParameters(params);
        return params;
    }

    // Helper lambda: safely convert a C-string column to double, using fallback if SQL NULL
    auto parseOrDefault = [](const char* s, double fallback) {
        return s ? std::atof(s) : fallback;
    };

    params.wCgpa         = parseOrDefault(row[0],  params.wCgpa);
    params.wGpa          = parseOrDefault(row[1],  params.wGpa);
    params.wLab          = parseOrDefault(row[2],  params.wLab);
    params.wCa           = parseOrDefault(row[3],  params.wCa);
    params.wDrop         = parseOrDefault(row[4],  params.wDrop);
    params.beta0         = parseOrDefault(row[5],  params.beta0);
    params.beta1         = parseOrDefault(row[6],  params.beta1);
    params.beta2         = parseOrDefault(row[7],  params.beta2);
    params.beta3         = parseOrDefault(row[8],  params.beta3);
    params.beta4         = parseOrDefault(row[9],  params.beta4);
    params.beta5         = parseOrDefault(row[10], params.beta5);
    params.medThreshold  = parseOrDefault(row[11], params.medThreshold);
    params.highThreshold = parseOrDefault(row[12], params.highThreshold);
    return params;
}

/**
 * @brief Saves weights, Logistic Regression betas, and risk thresholds to `ai_parameters` row #1.
 *        Uses MySQL `ON DUPLICATE KEY UPDATE` so it works whether row #1 exists or not (upsert).
 */
bool RiskEngine::saveParameters(const AIParameters& params) {
    std::ostringstream oss;
    oss << std::fixed
        << "INSERT INTO ai_parameters "
           "(param_id, w_cgpa, w_gpa, w_lab, w_ca, w_drop, "
           "beta_0, beta_1, beta_2, beta_3, beta_4, beta_5, med_threshold, high_threshold) "
        << "VALUES (1, "
        << std::setprecision(3)
        << params.wCgpa << ", " << params.wGpa << ", " << params.wLab << ", "
        << params.wCa << ", " << params.wDrop << ", "
        << std::setprecision(4)
        << params.beta0 << ", " << params.beta1 << ", " << params.beta2 << ", "
        << params.beta3 << ", " << params.beta4 << ", " << params.beta5 << ", "
        << std::setprecision(2)
        << params.medThreshold << ", " << params.highThreshold << ") "
        << "ON DUPLICATE KEY UPDATE "
        << std::setprecision(3)
        << "w_cgpa = VALUES(w_cgpa), w_gpa = VALUES(w_gpa), w_lab = VALUES(w_lab), "
        << "w_ca = VALUES(w_ca), w_drop = VALUES(w_drop), "
        << std::setprecision(4)
        << "beta_0 = VALUES(beta_0), beta_1 = VALUES(beta_1), beta_2 = VALUES(beta_2), "
        << "beta_3 = VALUES(beta_3), beta_4 = VALUES(beta_4), beta_5 = VALUES(beta_5), "
        << std::setprecision(2)
        << "med_threshold = VALUES(med_threshold), high_threshold = VALUES(high_threshold)";

    return db_.execute(oss.str());
}

/**
 * @brief Resets all AI parameters back to the default constructor values of `AIParameters`.
 */
bool RiskEngine::resetDefaultParameters() {
    AIParameters defaults;
    return saveParameters(defaults);
}

/**
 * @brief Evaluates a student's academic metrics using the provided `AIParameters`.
 *
 * Computes:
 *   1. Deficits d1..d5
 *   2. Weighted Score S_weighted in [0, 100]
 *   3. Logistic Regression probability P_ML in [0, 100]
 *   4. Hybrid Score R_final = 0.5 * S_weighted + 0.5 * P_ML
 *   5. Risk Level tier ("HIGH", "MEDIUM", or "LOW")
 */
RiskResult RiskEngine::evaluate(double cgpa, double gpa, double lab, double ca,
                                const AIParameters& params) const {
    RiskResult r;
    auto d = computeDeficits(cgpa, gpa, lab, ca);
    r.d1 = d[0];
    r.d2 = d[1];
    r.d3 = d[2];
    r.d4 = d[3];
    r.d5 = d[4];

    // Step 1: Rule-based weighted linear combination of deficits, scaled to 0-100
    double rawWeighted = (params.wCgpa * r.d1 +
                          params.wGpa  * r.d2 +
                          params.wLab  * r.d3 +
                          params.wCa   * r.d4 +
                          params.wDrop * r.d5) * 100.0;
    r.weightedScore = clamp(rawWeighted, 0.0, 100.0);

    // Step 2: ML Logistic Regression log-odds (z) -> probability P_ML via sigmoid
    double z = params.beta0 +
               params.beta1 * r.d1 +
               params.beta2 * r.d2 +
               params.beta3 * r.d3 +
               params.beta4 * r.d4 +
               params.beta5 * r.d5;
    r.mlProbability = clamp(sigmoid(z) * 100.0, 0.0, 100.0);

    // Step 3: Hybrid fusion gives equal 50/50 weight to domain weights and learned ML model
    r.finalScore = clamp(0.5 * r.weightedScore + 0.5 * r.mlProbability, 0.0, 100.0);

    // Step 4: Map continuous risk score to discrete intervention tier
    if (r.finalScore >= params.highThreshold) {
        r.riskLevel = "HIGH";
    } else if (r.finalScore >= params.medThreshold) {
        r.riskLevel = "MEDIUM";
    } else {
        r.riskLevel = "LOW";
    }
    return r;
}

/**
 * @brief Convenience overload: loads current `AIParameters` from MySQL and evaluates.
 */
RiskResult RiskEngine::evaluate(double cgpa, double gpa, double lab, double ca) {
    AIParameters params = loadParameters();
    return evaluate(cgpa, gpa, lab, ca, params);
}

/**
 * @brief Trains the Logistic Regression model from scratch using Batch Gradient Descent.
 *
 * Mathematical steps:
 *   - Loads all `HISTORICAL` student rows with non-null `actual_outcome` (y in {0, 1}).
 *   - Initializes weights beta = [0, 0, 0, 0, 0, 0].
 *   - For each epoch:
 *       1. Accumulate gradients over ALL samples (Batch GD):
 *            error_i = sigmoid(z_i) - y_i
 *            dL/dbeta_0 += error_i
 *            dL/dbeta_j += error_i * x_{i,j}   (for j = 1..5)
 *       2. Update each parameter in the opposite direction of the mean gradient:
 *            beta_j := beta_j - learningRate * (grad_j / N)
 *   - Saves the learned beta_0..beta_5 into `ai_parameters` (preserving feature weights & thresholds).
 *   - Prints initial vs. final Binary Cross-Entropy (BCE) loss and confusion-matrix metrics.
 */
bool RiskEngine::trainLogisticRegression(double learningRate, int epochs) {
    struct TrainingSample {
        std::array<double, 5> x; // Feature vector [d1, d2, d3, d4, d5]
        double y;                // Ground-truth binary label: 0.0 = Safe, 1.0 = Failed/Probation
    };

    const std::string sql =
        "SELECT cgpa, gpa, lab_assessment, continuous_assess, actual_outcome "
        "FROM students "
        "WHERE record_type = 'HISTORICAL' AND actual_outcome IS NOT NULL";

    MysqlResult res = db_.query(sql);
    if (!res.valid()) {
        std::cout << ConsoleUI::RED << "  Failed to fetch historical training data: "
                  << db_.lastError() << "\n" << ConsoleUI::RESET;
        return false;
    }

    // Build the in-memory training dataset
    std::vector<TrainingSample> dataset;
    MYSQL_ROW row;
    while ((row = res.fetchRow()) != nullptr) {
        if (!row[0] || !row[1] || !row[2] || !row[3] || !row[4]) {
            continue;
        }
        double cgpa = std::atof(row[0]);
        double gpa  = std::atof(row[1]);
        double lab  = std::atof(row[2]);
        double ca   = std::atof(row[3]);
        double y    = (std::atoi(row[4]) != 0) ? 1.0 : 0.0;
        dataset.push_back({computeDeficits(cgpa, gpa, lab, ca), y});
    }

    if (dataset.size() < 2) {
        std::cout << ConsoleUI::RED
                  << "  Insufficient HISTORICAL records (found " << dataset.size()
                  << ", need at least 2) to train Logistic Regression.\n" << ConsoleUI::RESET;
        return false;
    }

    // Start from neutral zero coefficients for clean Batch Gradient Descent convergence
    std::array<double, 6> beta = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    const double n = static_cast<double>(dataset.size());

    // Helper lambda to compute mean Binary Cross-Entropy (Log-Loss):
    //   BCE = -(1/N) * sum( y*log(p) + (1-y)*log(1-p) )
    // Probabilities are clamped away from 0 and 1 so std::log(0) never occurs.
    auto computeLoss = [&](const std::array<double, 6>& b) {
        double loss = 0.0;
        for (const auto& s : dataset) {
            double z = b[0] + b[1] * s.x[0] + b[2] * s.x[1] +
                       b[3] * s.x[2] + b[4] * s.x[3] + b[5] * s.x[4];
            double p = clamp(sigmoid(z), 1e-12, 1.0 - 1e-12);
            loss -= (s.y * std::log(p) + (1.0 - s.y) * std::log(1.0 - p));
        }
        return loss / n;
    };

    double initialLoss = computeLoss(beta);

    // Batch Gradient Descent optimization loop
    for (int epoch = 0; epoch < epochs; ++epoch) {
        std::array<double, 6> grad = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0};

        // Pass 1: Accumulate error-weighted gradients across every sample in the dataset
        for (const auto& s : dataset) {
            double z = beta[0] + beta[1] * s.x[0] + beta[2] * s.x[1] +
                       beta[3] * s.x[2] + beta[4] * s.x[3] + beta[5] * s.x[4];
            double pred = sigmoid(z);
            double err  = pred - s.y; // Derivative of BCE loss w.r.t. z simplifies neatly to (pred - y)

            grad[0] += err; // Intercept feature x_0 is implicitly 1.0
            for (std::size_t j = 0; j < 5; ++j) {
                grad[j + 1] += err * s.x[j];
            }
        }

        // Pass 2: Take one gradient step using the average gradient across all N samples
        for (std::size_t j = 0; j < 6; ++j) {
            beta[j] -= learningRate * (grad[j] / n);
        }
    }

    double finalLoss = computeLoss(beta);

    // Load existing parameters so we preserve custom feature weights & thresholds,
    // and only overwrite the learned Logistic Regression beta coefficients.
    AIParameters params = loadParameters();
    params.beta0 = beta[0];
    params.beta1 = beta[1];
    params.beta2 = beta[2];
    params.beta3 = beta[3];
    params.beta4 = beta[4];
    params.beta5 = beta[5];

    if (!saveParameters(params)) {
        std::cout << ConsoleUI::RED << "  Failed to persist learned coefficients: "
                  << db_.lastError() << "\n" << ConsoleUI::RESET;
        return false;
    }

    std::cout << ConsoleUI::GREEN << "\n  [OK] Logistic Regression training completed!\n"
              << ConsoleUI::RESET;
    std::cout << std::fixed << std::setprecision(4)
              << "  Training Samples   : " << dataset.size() << " HISTORICAL records\n"
              << "  Epochs / Alpha     : " << epochs << " / " << std::setprecision(2) << learningRate << "\n"
              << std::setprecision(4)
              << "  Initial BCE Loss   : " << initialLoss << "\n"
              << "  Final BCE Loss     : " << finalLoss << "\n"
              << "  Learned Betas      : b0=" << params.beta0
              << ", b1=" << params.beta1
              << ", b2=" << params.beta2
              << ", b3=" << params.beta3
              << ", b4=" << params.beta4
              << ", b5=" << params.beta5 << "\n";

    // Automatically show post-training evaluation metrics on the historical dataset
    printModelEvaluation(evaluateHistoricalModel(params));
    return true;
}

/**
 * @brief Computes confusion matrix counts (TP, TN, FP, FN) and classification metrics
 *        (Accuracy, Precision, Recall, F1-Score, BCE Loss) over HISTORICAL records.
 *
 * Uses standard probability threshold `p >= 0.5` to classify a sample as At-Risk (1).
 */
ModelEvaluationMetrics RiskEngine::evaluateHistoricalModel(const AIParameters& params) {
    ModelEvaluationMetrics m;
    const std::string sql =
        "SELECT cgpa, gpa, lab_assessment, continuous_assess, actual_outcome "
        "FROM students "
        "WHERE record_type = 'HISTORICAL' AND actual_outcome IS NOT NULL";

    MysqlResult res = db_.query(sql);
    if (!res.valid()) {
        std::cout << ConsoleUI::RED << "  Failed to fetch historical data for evaluation: "
                  << db_.lastError() << "\n" << ConsoleUI::RESET;
        return m;
    }

    double totalLoss = 0.0;
    MYSQL_ROW row;
    while ((row = res.fetchRow()) != nullptr) {
        if (!row[0] || !row[1] || !row[2] || !row[3] || !row[4]) {
            continue;
        }
        double cgpa = std::atof(row[0]);
        double gpa  = std::atof(row[1]);
        double lab  = std::atof(row[2]);
        double ca   = std::atof(row[3]);
        int actual  = (std::atoi(row[4]) != 0) ? 1 : 0;

        auto x = computeDeficits(cgpa, gpa, lab, ca);
        double z = params.beta0 + params.beta1 * x[0] + params.beta2 * x[1] +
                   params.beta3 * x[2] + params.beta4 * x[3] + params.beta5 * x[4];
        double p = clamp(sigmoid(z), 1e-12, 1.0 - 1e-12);

        double y = static_cast<double>(actual);
        totalLoss -= (y * std::log(p) + (1.0 - y) * std::log(1.0 - p));

        // Binary prediction at 50% probability decision boundary
        int pred = (p >= 0.5) ? 1 : 0;
        if (actual == 1 && pred == 1) ++m.tp;
        else if (actual == 0 && pred == 0) ++m.tn;
        else if (actual == 0 && pred == 1) ++m.fp;
        else ++m.fn;
        ++m.totalSamples;
    }

    // Derive aggregate percentages while guarding every denominator against zero division
    if (m.totalSamples > 0) {
        double n = static_cast<double>(m.totalSamples);
        m.bceLoss  = totalLoss / n;
        m.accuracy = (static_cast<double>(m.tp + m.tn) / n) * 100.0;
        if (m.tp + m.fp > 0) {
            m.precision = (static_cast<double>(m.tp) / static_cast<double>(m.tp + m.fp)) * 100.0;
        }
        if (m.tp + m.fn > 0) {
            m.recall = (static_cast<double>(m.tp) / static_cast<double>(m.tp + m.fn)) * 100.0;
        }
        if (m.precision + m.recall > 0.0) {
            // F1 = 2 * (Precision * Recall) / (Precision + Recall)
            m.f1Score = (2.0 * m.precision * m.recall) / (m.precision + m.recall);
        }
    }
    return m;
}

/**
 * @brief Prints the 2x2 confusion matrix and performance metrics in a clear console layout.
 */
void RiskEngine::printModelEvaluation(const ModelEvaluationMetrics& m) const {
    ConsoleUI::printSubHeader("Logistic Regression Evaluation (HISTORICAL Dataset, P_ML >= 50%)");
    if (m.totalSamples == 0) {
        std::cout << ConsoleUI::YELLOW << "  No HISTORICAL records with actual_outcome found.\n"
                  << ConsoleUI::RESET;
        return;
    }

    std::cout << "  Confusion Matrix (n = " << m.totalSamples << "):\n"
              << "                       Predicted Safe (0)   Predicted At-Risk (1)\n"
              << "    Actual Safe (0)    |   TN = " << std::setw(4) << m.tn
              << "         |   FP = " << std::setw(4) << m.fp << "\n"
              << "    Actual At-Risk (1) |   FN = " << std::setw(4) << m.fn
              << "         |   TP = " << std::setw(4) << m.tp << "\n\n"
              << std::fixed << std::setprecision(2)
              << "  Accuracy           : " << m.accuracy  << "% (" << (m.tp + m.tn) << "/" << m.totalSamples << ")\n"
              << "  Precision (At-Risk): " << m.precision << "%\n"
              << "  Recall (At-Risk)   : " << m.recall    << "%\n"
              << "  F1-Score           : " << m.f1Score   << "%\n"
              << std::setprecision(4)
              << "  BCE Log-Loss       : " << m.bceLoss   << "\n";
}

/**
 * @brief Interactive "What-If" Academic Recovery Simulator (read-only; never writes to DB).
 *
 * Advisors can load an existing student's marks as a baseline (or enter custom hypothetical
 * baseline marks) and experiment with target GPA/Lab/CA improvements to see how much
 * a student's risk score and tier would drop—helpful for setting realistic recovery goals
 * during counseling sessions.
 */
void RiskEngine::runWhatIfSimulator() {
    ConsoleUI::printSubHeader("\"What-If\" Academic Recovery Simulator (Read-Only Simulation)");
    AIParameters params = loadParameters();

    double baseCgpa = 2.00;
    double baseGpa  = 1.50;
    double baseLab  = 45.0;
    double baseCa   = 45.0;
    std::string label = "Custom Hypothetical Student";

    std::string key = ConsoleUI::readLine(
        "  Enter Student ID or Matric No to load baseline (or press Enter for custom input): ", true);
    if (std::cin.eof()) return;

    if (!key.empty()) {
        // Load baseline metrics from MySQL for the requested student
        bool allDigits = std::all_of(key.begin(), key.end(), [](unsigned char ch) {
            return std::isdigit(ch) != 0;
        });
        std::ostringstream sql;
        sql << "SELECT matric_no, full_name, course, cgpa, gpa, lab_assessment, continuous_assess "
            << "FROM students WHERE ";
        if (allDigits) {
            sql << "student_id = " << key << " OR UPPER(matric_no) = UPPER('"
                << db_.escapeString(key) << "')";
        } else {
            sql << "UPPER(matric_no) = UPPER('" << db_.escapeString(key) << "')";
        }
        sql << " LIMIT 1";

        MysqlResult res = db_.query(sql.str());
        MYSQL_ROW row = res.valid() ? res.fetchRow() : nullptr;
        if (row == nullptr) {
            std::cout << ConsoleUI::RED << "  Student '" << key << "' not found.\n"
                      << ConsoleUI::RESET;
            return;
        }
        label    = std::string(row[0] ? row[0] : "") + " - " + (row[1] ? row[1] : "") +
                   " (" + (row[2] ? row[2] : "") + ")";
        baseCgpa = row[3] ? std::atof(row[3]) : 0.0;
        baseGpa  = row[4] ? std::atof(row[4]) : 0.0;
        baseLab  = row[5] ? std::atof(row[5]) : 0.0;
        baseCa   = row[6] ? std::atof(row[6]) : 0.0;
    } else {
        std::cout << "\n  Enter baseline academic metrics:\n";
        baseCgpa = ConsoleUI::readDouble("    Baseline CGPA (0.00-4.00): ", 0.0, 4.0);
        baseGpa  = ConsoleUI::readDouble("    Baseline GPA  (0.00-4.00): ", 0.0, 4.0);
        baseLab  = ConsoleUI::readDouble("    Baseline Lab% (0.0-100.0): ", 0.0, 100.0);
        baseCa   = ConsoleUI::readDouble("    Baseline CA%  (0.0-100.0): ", 0.0, 100.0);
    }

    RiskResult before = evaluate(baseCgpa, baseGpa, baseLab, baseCa, params);

    // Loop allows testing multiple hypothetical targets against the same baseline
    do {
        std::cout << "\n  Baseline: " << ConsoleUI::BOLD << label << ConsoleUI::RESET << "\n"
                  << std::fixed << std::setprecision(2)
                  << "  Current Risk: " << before.finalScore << "/100  "
                  << ConsoleUI::riskBadge(before.riskLevel) << "\n\n"
                  << "  Enter target hypothetical marks (press [Enter] to keep baseline value):\n";

        std::ostringstream pCgpa, pGpa, pLab, pCa;
        pCgpa << std::fixed << std::setprecision(2) << "    Target CGPA [" << baseCgpa << "] (0.00-4.00): ";
        pGpa  << std::fixed << std::setprecision(2) << "    Target GPA  [" << baseGpa  << "] (0.00-4.00): ";
        pLab  << std::fixed << std::setprecision(2) << "    Target Lab% [" << baseLab  << "%] (0-100)  : ";
        pCa   << std::fixed << std::setprecision(2) << "    Target CA%  [" << baseCa   << "%] (0-100)  : ";

        double simCgpa = ConsoleUI::readOptionalDouble(pCgpa.str(), 0.0, 4.0, baseCgpa);
        double simGpa  = ConsoleUI::readOptionalDouble(pGpa.str(),  0.0, 4.0, baseGpa);
        double simLab  = ConsoleUI::readOptionalDouble(pLab.str(),  0.0, 100.0, baseLab);
        double simCa   = ConsoleUI::readOptionalDouble(pCa.str(),   0.0, 100.0, baseCa);
        if (std::cin.eof()) return;

        RiskResult after = evaluate(simCgpa, simGpa, simLab, simCa, params);

        // Local helper lambda to print a side-by-side Baseline vs. Simulated comparison row with delta
        auto printCompRow = [](const std::string& name, double b, double a, const std::string& unit) {
            double diff = a - b;
            std::cout << "  " << std::left << std::setw(22) << name
                      << std::right << std::fixed << std::setprecision(2)
                      << std::setw(10) << b << unit
                      << std::setw(12) << a << unit
                      << "   (" << (diff >= 0.0 ? "+" : "") << diff << unit << ")\n";
        };

        std::cout << "\n  " << ConsoleUI::BOLD << "Simulation Comparison (No Database Changes Saved):"
                  << ConsoleUI::RESET << "\n"
                  << "  " << std::string(64, '-') << "\n"
                  << "  " << std::left << std::setw(22) << "Metric"
                  << std::right << std::setw(11) << "Baseline"
                  << std::setw(13) << "Simulated"
                  << "   Delta\n"
                  << "  " << std::string(64, '-') << "\n";
        printCompRow("CGPA",               baseCgpa,             simCgpa,             "");
        printCompRow("Latest GPA",         baseGpa,              simGpa,              "");
        printCompRow("Lab Assessment",     baseLab,              simLab,              "%");
        printCompRow("Continuous Assess.", baseCa,               simCa,               "%");
        std::cout << "  " << std::string(64, '-') << "\n";
        printCompRow("Weighted Score",     before.weightedScore, after.weightedScore, "");
        printCompRow("ML Risk Prob.",      before.mlProbability, after.mlProbability, "%");
        printCompRow("Final Risk Score",   before.finalScore,    after.finalScore,    "");
        std::cout << "  " << std::string(64, '-') << "\n"
                  << "  Risk Tier Transition : " << ConsoleUI::riskBadge(before.riskLevel)
                  << "  ->  " << ConsoleUI::riskBadge(after.riskLevel) << "\n";

        // Provide actionable feedback showing distance from tier thresholds
        if (after.finalScore < params.medThreshold) {
            std::cout << ConsoleUI::GREEN << "  [OK] Target reaches LOW RISK (below "
                      << params.medThreshold << ").\n" << ConsoleUI::RESET;
        } else if (after.finalScore < params.highThreshold) {
            std::cout << ConsoleUI::YELLOW << "  [INFO] Target is MEDIUM RISK ("
                      << (after.finalScore - params.medThreshold)
                      << " pts above LOW RISK threshold " << params.medThreshold << ").\n"
                      << ConsoleUI::RESET;
        } else {
            std::cout << ConsoleUI::RED << "  [ALERT] Target remains HIGH RISK ("
                      << (after.finalScore - params.highThreshold)
                      << " pts above HIGH RISK threshold " << params.highThreshold << ").\n"
                      << ConsoleUI::RESET;
        }
    } while (!std::cin.eof() && ConsoleUI::confirmAction("\n  Test another scenario for this baseline?"));
}

/**
 * @brief Batch-recalculates `risk_score` and `risk_level` for every ACTIVE student in MySQL.
 *        Called automatically after weights, thresholds, or ML betas change.
 *
 * Note: All rows are fetched and evaluated into `updates` first before executing UPDATE
 * queries, so the `MysqlResult` buffer can be cleanly released first.
 *
 * @return Number of student records updated, or -1 if the initial SELECT query failed.
 */
int RiskEngine::recalculateAllActiveStudents() {
    AIParameters params = loadParameters();
    const std::string sql =
        "SELECT student_id, cgpa, gpa, lab_assessment, continuous_assess "
        "FROM students WHERE record_type = 'ACTIVE'";

    MysqlResult res = db_.query(sql);
    if (!res.valid()) {
        std::cout << ConsoleUI::RED << "  Failed to query ACTIVE students: "
                  << db_.lastError() << "\n" << ConsoleUI::RESET;
        return -1;
    }

    struct PendingUpdate {
        int id;
        double score;
        std::string level;
    };
    std::vector<PendingUpdate> updates;

    MYSQL_ROW row;
    while ((row = res.fetchRow()) != nullptr) {
        int id      = row[0] ? std::atoi(row[0]) : 0;
        double cgpa = row[1] ? std::atof(row[1]) : 0.0;
        double gpa  = row[2] ? std::atof(row[2]) : 0.0;
        double lab  = row[3] ? std::atof(row[3]) : 0.0;
        double ca   = row[4] ? std::atof(row[4]) : 0.0;

        RiskResult result = evaluate(cgpa, gpa, lab, ca, params);
        updates.push_back({id, result.finalScore, result.riskLevel});
    }

    int updatedCount = 0;
    for (const auto& u : updates) {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(2)
            << "UPDATE students SET risk_score = " << u.score
            << ", risk_level = '" << db_.escapeString(u.level) << "' "
            << "WHERE student_id = " << u.id;
        if (db_.execute(oss.str())) {
            ++updatedCount;
        }
    }
    return updatedCount;
}

/**
 * @brief Displays all current feature weights, Logistic Regression coefficients, and thresholds.
 */
void RiskEngine::displayParameters(const AIParameters& p) const {
    ConsoleUI::printSubHeader("Current AI Model Parameters (ai_parameters #1)");
    std::cout << std::fixed << std::setprecision(3)
              << "  Feature Weights (S_weighted):\n"
              << "    w_cgpa (d1) : " << p.wCgpa << "\n"
              << "    w_gpa  (d2) : " << p.wGpa  << "\n"
              << "    w_lab  (d3) : " << p.wLab  << "\n"
              << "    w_ca   (d4) : " << p.wCa   << "\n"
              << "    w_drop (d5) : " << p.wDrop << "\n"
              << "    Weight Sum  : " << (p.wCgpa + p.wGpa + p.wLab + p.wCa + p.wDrop) << "\n\n"
              << std::setprecision(4)
              << "  Logistic Regression Coefficients (P_ML):\n"
              << "    beta_0 (Intercept) : " << p.beta0 << "\n"
              << "    beta_1 (CGPA)      : " << p.beta1 << "\n"
              << "    beta_2 (GPA)       : " << p.beta2 << "\n"
              << "    beta_3 (Lab)       : " << p.beta3 << "\n"
              << "    beta_4 (CA)        : " << p.beta4 << "\n"
              << "    beta_5 (Drop)      : " << p.beta5 << "\n\n"
              << std::setprecision(2)
              << "  Risk Tier Thresholds:\n"
              << "    LOW RISK    : R_final <  " << p.medThreshold << "\n"
              << "    MEDIUM RISK : " << p.medThreshold << " <= R_final < " << p.highThreshold << "\n"
              << "    HIGH RISK   : R_final >= " << p.highThreshold << "\n";
}

/**
 * @brief Runs the interactive Module 3.0 submenu for configuring, training, evaluating,
 *        and simulating the AI Risk Engine.
 */
void RiskEngine::runParameterMenu() {
    while (true) {
        ConsoleUI::printHeader("MODULE 3.0 - AI RISK ENGINE & PARAMETER MANAGEMENT");
        std::cout << "  [1] View Current Weights, Regression Betas & Thresholds\n"
                  << "  [2] Update Weighted Risk Feature Weights (w1 - w5)\n"
                  << "  [3] Update Risk Classification Thresholds\n"
                  << "  [4] Train Logistic Regression Model (Gradient Descent) & Recalculate Cohort\n"
                  << "  [5] Evaluate Model Performance (Confusion Matrix & Metrics)\n"
                  << "  [6] \"What-If\" Academic Recovery Simulator (Hypothetical Grades)\n"
                  << "  [7] Recalculate All Active Student Risk Scores\n"
                  << "  [8] Reset AI Parameters to Default Values\n"
                  << "  [0] Back to Main Menu\n";

        int choice = ConsoleUI::readInt("\nSelect option [0-8]: ", 0, 8);
        if (choice == 0 || std::cin.eof()) {
            return;
        }

        if (choice == 1) {
            // [1] Read-only view of current parameters
            displayParameters(loadParameters());
            ConsoleUI::pauseScreen();
        } else if (choice == 2) {
            // [2] Edit feature weights w1..w5, optionally normalizing them to sum to 1.000
            AIParameters p = loadParameters();
            displayParameters(p);
            std::cout << "\nEnter new feature weights (0.000 - 1.000):\n";
            p.wCgpa = ConsoleUI::readDouble("  w_cgpa (CGPA deficit)       : ", 0.0, 1.0);
            p.wGpa  = ConsoleUI::readDouble("  w_gpa  (Latest GPA deficit) : ", 0.0, 1.0);
            p.wLab  = ConsoleUI::readDouble("  w_lab  (Lab deficit)        : ", 0.0, 1.0);
            p.wCa   = ConsoleUI::readDouble("  w_ca   (CA deficit)         : ", 0.0, 1.0);
            p.wDrop = ConsoleUI::readDouble("  w_drop (Grade drop delta)   : ", 0.0, 1.0);

            double sum = p.wCgpa + p.wGpa + p.wLab + p.wCa + p.wDrop;
            if (sum <= 0.0) {
                std::cout << ConsoleUI::RED << "  Total weight cannot be zero. Update aborted.\n"
                          << ConsoleUI::RESET;
                ConsoleUI::pauseScreen();
                continue;
            }
            // Offer automatic normalization if the weights don't already sum to ~1.000
            if (std::fabs(sum - 1.0) > 0.001) {
                std::cout << ConsoleUI::YELLOW << "  Note: Weights sum to " << std::fixed
                          << std::setprecision(3) << sum << " (recommended: 1.000).\n" << ConsoleUI::RESET;
                if (ConsoleUI::confirmAction("  Auto-normalize weights so they sum to 1.000?")) {
                    p.wCgpa /= sum;
                    p.wGpa  /= sum;
                    p.wLab  /= sum;
                    p.wCa   /= sum;
                    p.wDrop /= sum;
                }
            }

            if (saveParameters(p)) {
                int count = recalculateAllActiveStudents();
                std::cout << ConsoleUI::GREEN << "  [OK] Weights saved and recalculated "
                          << count << " active students.\n" << ConsoleUI::RESET;
            } else {
                std::cout << ConsoleUI::RED << "  Failed to save weights: " << db_.lastError()
                          << "\n" << ConsoleUI::RESET;
            }
            ConsoleUI::pauseScreen();
        } else if (choice == 3) {
            // [3] Edit MEDIUM and HIGH thresholds (enforcing med < high)
            AIParameters p = loadParameters();
            displayParameters(p);
            double med = ConsoleUI::readDouble("\n  New MEDIUM risk threshold (1.0 - 98.0): ", 1.0, 98.0);
            double high = ConsoleUI::readDouble("  New HIGH risk threshold (" +
                                                std::to_string(static_cast<int>(med + 1)) + " - 99.0): ",
                                                med + 0.01, 99.0);
            p.medThreshold = med;
            p.highThreshold = high;
            if (saveParameters(p)) {
                int count = recalculateAllActiveStudents();
                std::cout << ConsoleUI::GREEN << "  [OK] Thresholds updated and recalculated "
                          << count << " active students.\n" << ConsoleUI::RESET;
            } else {
                std::cout << ConsoleUI::RED << "  Failed to save thresholds: " << db_.lastError()
                          << "\n" << ConsoleUI::RESET;
            }
            ConsoleUI::pauseScreen();
        } else if (choice == 4) {
            // [4] Train Logistic Regression via Batch Gradient Descent & refresh cohort scores
            double alpha = ConsoleUI::readDouble("  Learning rate alpha (default 0.10, range 0.001 - 2.0): ", 0.001, 2.0);
            int epochs   = ConsoleUI::readInt("  Training epochs (default 1000, range 50 - 20000): ", 50, 20000);
            if (trainLogisticRegression(alpha, epochs)) {
                int count = recalculateAllActiveStudents();
                std::cout << ConsoleUI::GREEN << "  [OK] Recalculated risk scores for "
                          << count << " active students.\n" << ConsoleUI::RESET;
            }
            ConsoleUI::pauseScreen();
        } else if (choice == 5) {
            // [5] Evaluate stored betas on HISTORICAL dataset without modifying parameters
            AIParameters p = loadParameters();
            printModelEvaluation(evaluateHistoricalModel(p));
            ConsoleUI::pauseScreen();
        } else if (choice == 6) {
            // [6] Launch read-only "What-If" academic recovery simulator
            runWhatIfSimulator();
            ConsoleUI::pauseScreen();
        } else if (choice == 7) {
            // [7] Manually trigger recalculation for all ACTIVE students
            int count = recalculateAllActiveStudents();
            if (count >= 0) {
                std::cout << ConsoleUI::GREEN << "  [OK] Recalculated risk scores for "
                          << count << " active students.\n" << ConsoleUI::RESET;
            }
            ConsoleUI::pauseScreen();
        } else if (choice == 8) {
            // [8] Restore factory defaults and recalculate cohort
            if (ConsoleUI::confirmAction("  Reset all AI weights, betas, and thresholds to defaults?")) {
                if (resetDefaultParameters()) {
                    int count = recalculateAllActiveStudents();
                    std::cout << ConsoleUI::GREEN << "  [OK] AI parameters reset to defaults; updated "
                              << count << " active students.\n" << ConsoleUI::RESET;
                } else {
                    std::cout << ConsoleUI::RED << "  Failed to reset parameters: " << db_.lastError()
                              << "\n" << ConsoleUI::RESET;
                }
            }
            ConsoleUI::pauseScreen();
        }
    }
}
