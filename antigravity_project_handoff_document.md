# Project Handoff & Context Specification for Google Antigravity

## 1. Project Overview & Academic Context

* **Project Title:** AI-Powered Student Academic Performance Risk Predictor & Early Intervention System

* **Course:** BAXU 2913 – Workshop 1

* **Institution:** Universiti Teknikal Malaysia Melaka (UTeM), Faculty of Artificial Intelligence and Cyber Security (FAICS)

* **Student / Developer:** Muhammad Aiman Alif Bin Zaizi Pikri (Course: BAXI)

* **Project Domain:** Artificial Intelligence & Education (Others) / Community Services

* **Current Status:** Project proposal has been completed and submitted. We are now in the **full software implementation phase**.

## 2. Hard Technical Constraints (Mandatory)

Antigravity MUST strictly adhere to these workshop restrictions at all times:

1. **Programming Language:** Pure **C++17** ONLY. Do NOT use Python, Java, C#, or external machine learning libraries (no `scikit-learn`, `pandas`, or `TensorFlow`). All machine learning and statistical math must be implemented natively using C++ standard libraries (`<cmath>`, `<vector>`, `<algorithm>`, `<numeric>`).

2. **Database:** **MySQL / MariaDB** ONLY, hosted locally via **XAMPP** (`127.0.0.1`, port `3306`, default user `root`, empty password `""`). Do NOT use SQLite or flat-file storage as the primary database.

3. **Operating System & Toolchain:** Windows with **MSYS2 UCRT64** (`g++` compiler) and the native C MariaDB/MySQL client library (`mingw-w64-ucrt-x86_64-libmariadbclient`).

4. **User Interface:** Clean, structured, interactive **Console / Terminal UI** built with `<iostream>`, `<iomanip>`, and ANSI escape codes for color-coded risk badges (`[LOW RISK]`, `[MEDIUM RISK]`, `[HIGH RISK]`). Ensure full input validation so invalid menu inputs never cause infinite `std::cin` loops.

## 3. Core Course Requirements (BAXU 2913 Rubric Alignment)

To pass the Workshop 1 evaluation, the C++ application must implement:

1. **Authentication System:** Login screen verifying Academic Advisor / Admin credentials against the MySQL `users` table.

2. **Minimum 3 Full CRUD Database Modules:**

   * **Module 2.0 – Student & Academic Assessment Management (CRUD):** Create, Read/Search, Update, and Delete student profiles and academic assessment marks.

   * **Module 4.0 – Early Intervention & Counseling Tracking (CRUD):** Create, Read, Update (status & advisor notes), and Delete/Archive intervention logs for flagged at-risk students.

   * **Module 3.0b – AI Parameter & Risk Threshold Management (CRUD):** Read, Update, and Reset feature weights, model coefficients, and risk classification thresholds stored in MySQL.

3. **Complex Calculation / AI Prediction Engine (Module 3.0a):**

   * Hybrid risk prediction combining a configurable **Weighted Academic Risk Score** and a native **Logistic Regression Classifier** trained via **Gradient Descent** on historical student records in MySQL.

4. **Analytical Report Generator (Module 5.0):**

   * Terminal-based cohort risk distribution summary, average metrics breakdown, horizontal ASCII bar charts, and **CSV file export** (`<fstream>`) compatible with Microsoft Excel.

## 4. Structure Chart Architecture

Mirror the approved 3-level Structure Chart from the project proposal across modular `.h` and `.cpp` files:

```
[ 1.0 Main System (main.cpp) ]
 ├── [ 2.0 Student & Assessment Module (StudentManager) ]
 │    ├── 2.1 Add Student & Assessment Marks (Create)
 │    ├── 2.2 View / Search Student Records (Read)
 │    ├── 2.3 Update Student Profile & Marks (Update -> auto-recalculates risk)
 │    └── 2.4 Delete Student Record (Delete)
 │
 ├── [ 3.0 AI Risk Score Calculation Engine (RiskEngine) ]
 │    ├── 3.1 Fetch & Normalize Student Metrics
 │    ├── 3.2 Train Logistic Regression Model (Gradient Descent on Historical Data)
 │    ├── 3.3 Compute Hybrid Risk Score & Classify Tier (Low / Medium / High)
 │    └── 3.4 Manage AI Weights & Risk Thresholds (CRUD on ai_parameters)
 │
 ├── [ 4.0 Early Intervention & Counseling Module (InterventionManager) ]
 │    ├── 4.1 Create Counseling / Intervention Case (Create)
 │    ├── 4.2 View Active & Flagged Student Cases (Read)
 │    ├── 4.3 Update Case Status & Advisor Notes (Update)
 │    └── 4.4 Delete / Archive Resolved Case (Delete)
 │
 └── [ 5.0 Analytical Report & Export Generator (ReportGenerator) ]
      ├── 5.1 Display Cohort Risk Summary & ASCII Bar Chart
      └── 5.2 Export Full Cohort & Intervention Report to CSV

```

## 5. AI Prediction Engine Specification (`RiskEngine`)

### 5.1 Input Features & Normalization

Each student is evaluated using **four academic inputs** plus **one derived trajectory indicator**. Because raw scales differ (`0.00–4.00` vs. `0–100%`), all inputs must be normalized to `[0.0, 1.0]` and converted into **Risk Deficits** ($d_i \in [0.0, 1.0]$, where $0.0$ = no risk and $1.0$ = maximum risk):

1. **CGPA (**$0.00 - 4.00$**):**
   

   $$
   d_1 = 1.0 - \frac{\text{CGPA}}{4.0}
   $$

2. **GPA – Latest Semester (**$0.00 - 4.00$**):**
   

   $$
   d_2 = 1.0 - \frac{\text{GPA}}{4.0}
   $$

3. **Lab Assessment (**$0.0\% - 100.0\%$**):**
   

   $$
   d_3 = 1.0 - \frac{\text{Lab}}{100.0}
   $$

4. **Continuous Assessment (**$0.0\% - 100.0\%$**):**
   

   $$
   d_4 = 1.0 - \frac{\text{CA}}{100.0}
   $$

5. **Grade Drop Trajectory (**$\Delta G$**):** Captures sudden current-semester decline even when cumulative CGPA is still high:
   

   $$
   d_5 = \max\left(0.0,\ \frac{\text{CGPA} - \text{GPA}}{4.0}\right)
   $$

### 5.2 Hybrid Risk Calculation

1. **Weighted Academic Risk Score (**$S_{\text{weighted}} \in [0, 100]$**):**
   Uses configurable weights from `ai_parameters` (default: $w_1 = 0.15$, $w_2 = 0.20$, $w_3 = 0.25$, $w_4 = 0.30$, $w_5 = 0.10$):
   

   $$
   S_{\text{weighted}} = (w_1 d_1 + w_2 d_2 + w_3 d_3 + w_4 d_4 + w_5 d_5) \times 100.0
   $$

2. **Native Logistic Regression Probability (**$P_{\text{ML}} \in [0, 100]$**):**
   Trained via Batch Gradient Descent (e.g., learning rate $\alpha = 0.1$, $1000$ epochs) using rows in `students` where `record_type = 'HISTORICAL'` and `actual_outcome` $\in \{0, 1\}$. Learned coefficients ($\beta_0 \dots \beta_5$) are persisted to `ai_parameters`:
   

   $$
   z = \beta_0 + \beta_1 d_1 + \beta_2 d_2 + \beta_3 d_3 + \beta_4 d_4 + \beta_5 d_5
   $$

   $$
   P_{\text{ML}} = \frac{1.0}{1.0 + e^{-z}} \times 100.0
   $$

3. **Final Combined Risk Score (**$R_{\text{final}} \in [0, 100]$**):**
   

   $$
   R_{\text{final}} = 0.5 \cdot S_{\text{weighted}} + 0.5 \cdot P_{\text{ML}}
   $$

### 5.3 Risk Tier Classification

Using thresholds stored in `ai_parameters` (default: `med_threshold = 40.0`, `high_threshold = 70.0`):

* **LOW RISK:** $R_{\text{final}} < 40.0$

* **MEDIUM RISK:** $40.0 \le R_{\text{final}} < 70.0$

* **HIGH RISK:** $R_{\text{final}} \ge 70.0$

## 6. MySQL Database Schema (`schema.sql`)

Database name: `academic_risk_db`

```
CREATE DATABASE IF NOT EXISTS academic_risk_db;
USE academic_risk_db;

-- 1. System Users (Advisors & Admins)
CREATE TABLE IF NOT EXISTS users (
    user_id INT AUTO_INCREMENT PRIMARY KEY,
    username VARCHAR(50) NOT NULL UNIQUE,
    password VARCHAR(255) NOT NULL,
    full_name VARCHAR(100) NOT NULL,
    role ENUM('ADMIN', 'ADVISOR') DEFAULT 'ADVISOR'
);

-- 2. Students & Academic Assessments (Supports both Historical Training Data & Active Cohort)
CREATE TABLE IF NOT EXISTS students (
    student_id INT AUTO_INCREMENT PRIMARY KEY,
    matric_no VARCHAR(20) NOT NULL UNIQUE,
    full_name VARCHAR(100) NOT NULL,
    course VARCHAR(20) NOT NULL,
    cgpa DECIMAL(3,2) NOT NULL,
    gpa DECIMAL(3,2) NOT NULL,
    lab_assessment DECIMAL(5,2) NOT NULL,
    continuous_assess DECIMAL(5,2) NOT NULL,
    risk_score DECIMAL(5,2) DEFAULT 0.00,
    risk_level ENUM('LOW', 'MEDIUM', 'HIGH') DEFAULT 'LOW',
    record_type ENUM('ACTIVE', 'HISTORICAL') DEFAULT 'ACTIVE',
    actual_outcome TINYINT(1) DEFAULT NULL, -- 0 = Safe/Passed, 1 = Failed/Probation (Used for ML training)
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP
);

-- 3. Early Intervention & Counseling Logs
CREATE TABLE IF NOT EXISTS interventions (
    intervention_id INT AUTO_INCREMENT PRIMARY KEY,
    student_id INT NOT NULL,
    advisor_name VARCHAR(100) NOT NULL,
    action_plan VARCHAR(255) NOT NULL,
    counseling_notes TEXT,
    status ENUM('OPEN', 'IN_PROGRESS', 'RESOLVED') DEFAULT 'OPEN',
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    FOREIGN KEY (student_id) REFERENCES students(student_id) ON DELETE CASCADE
);

-- 4. AI Model Weights, Logistic Regression Coefficients & Thresholds
CREATE TABLE IF NOT EXISTS ai_parameters (
    param_id INT PRIMARY KEY DEFAULT 1,
    w_cgpa DECIMAL(4,3) DEFAULT 0.150,
    w_gpa DECIMAL(4,3) DEFAULT 0.200,
    w_lab DECIMAL(4,3) DEFAULT 0.250,
    w_ca DECIMAL(4,3) DEFAULT 0.300,
    w_drop DECIMAL(4,3) DEFAULT 0.100,
    beta_0 DECIMAL(8,4) DEFAULT -2.5000,
    beta_1 DECIMAL(8,4) DEFAULT 1.2000,
    beta_2 DECIMAL(8,4) DEFAULT 1.8000,
    beta_3 DECIMAL(8,4) DEFAULT 2.1000,
    beta_4 DECIMAL(8,4) DEFAULT 2.4000,
    beta_5 DECIMAL(8,4) DEFAULT 1.5000,
    med_threshold DECIMAL(5,2) DEFAULT 40.00,
    high_threshold DECIMAL(5,2) DEFAULT 70.00
);

```

*Note on Seed Data:* `schema.sql` must include:

* Default admin/advisor login (`admin` / `admin123`).

* 1 default row in `ai_parameters` (`param_id = 1`).

* At least **20 `HISTORICAL` student records** (`actual_outcome` = `0` or `1`) so the C++ Logistic Regression trainer has immediate data to train on.

* At least **15 `ACTIVE` student records** spanning Low, Medium, and High risk profiles (using realistic UTeM courses like `BAXI`, `BAXZ`, `BITP`, `BITS`).

* 3–5 sample `interventions` linked to High/Medium risk active students.

## 7. Project Directory Structure & Build Command

```
academic_risk_cpp/
├── .agents/
│   └── rules/
│       └── project-constraints.md   # Workspace rules enforcing C++17 + MySQL
├── ANTIGRAVITY_HANDOFF.md           # This specification file
├── schema.sql                       # Database tables & realistic UTeM seed data
├── main.cpp                         # 1.0 Main System (Login, menus, controller)
├── include/
│   ├── Database.h                   # RAII MySQL C API wrapper + query helpers
│   ├── StudentManager.h             # 2.0 Student & Assessment CRUD
│   ├── RiskEngine.h                 # 3.0 Logistic Regression + Weighted Scorer + Parameter CRUD
│   ├── InterventionManager.h        # 4.0 Intervention & Counseling CRUD
│   └── ReportGenerator.h            # 5.0 ASCII charts & CSV export
└── src/
    ├── Database.cpp
    ├── StudentManager.cpp
    ├── RiskEngine.cpp
    ├── InterventionManager.cpp
    └── ReportGenerator.cpp

```

### Windows Compilation Command (MSYS2 UCRT64 + XAMPP)

```
g++ -std=c++17 main.cpp src/*.cpp -Iinclude -IC:/msys64/ucrt64/include/mariadb -lmariadb -o AcademicRiskSystem.exe

```

## 8. Execution Instructions for Antigravity Agent

When asked to build or modify this workspace, execute in the following order:

1. **Create Workspace Rule:** Create `.agents/rules/project-constraints.md` summarizing Section 2 (C++17 only, XAMPP MySQL via `<mysql.h>` / `-lmariadb`, no Python).

2. **Generate Database Schema:** Create `schema.sql` with the 4 tables and full seed data (`users`, `ai_parameters`, 20 `HISTORICAL` rows, 15 `ACTIVE` rows, and sample `interventions`).

3. **Implement Core Infrastructure:** Write `include/Database.h` and `src/Database.cpp` using `mysql_init`, `mysql_real_connect`, `mysql_real_escape_string` (to prevent SQL injection), and clean error reporting.

4. **Implement AI Risk Engine:** Write `include/RiskEngine.h` and `src/RiskEngine.cpp` implementing normalization, Gradient Descent training on `HISTORICAL` records, hybrid scoring, batch recalculation of `ACTIVE` students, and CRUD updates for `ai_parameters`.

5. **Implement CRUD & Reporting Modules:** Write `StudentManager`, `InterventionManager`, and `ReportGenerator` (with `.csv` file export).

6. **Assemble & Compile:** Write `main.cpp`, compile with the `g++` command in Section 7, and fix any compiler or linker issues until `AcademicRiskSystem.exe` builds cleanly with zero errors.