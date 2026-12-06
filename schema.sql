-- ============================================================================
-- AI-Powered Student Academic Performance Risk Predictor & Early Intervention
-- Database Schema & Realistic UTeM Seed Data (MySQL / MariaDB - XAMPP)
-- Course: BAXU 2913 - Workshop 1 (UTeM FAICS)
--
-- This script is idempotent (safe to re-run):
--   - CREATE DATABASE/TABLE IF NOT EXISTS avoids errors if already created.
--   - INSERT IGNORE skips duplicate UNIQUE/PRIMARY keys.
--   - Seed interventions use WHERE NOT EXISTS to avoid duplicate sample cases.
-- ============================================================================

-- Create the application database with full UTF-8 support (utf8mb4)
CREATE DATABASE IF NOT EXISTS academic_risk_db
  CHARACTER SET utf8mb4
  COLLATE utf8mb4_unicode_ci;

USE academic_risk_db;

-- ----------------------------------------------------------------------------
-- 1. System Users (Advisors & Admins)
--    Stores login credentials and role-based access control ('ADMIN'/'ADVISOR').
-- ----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS users (
    user_id INT AUTO_INCREMENT PRIMARY KEY,      -- Surrogate primary key
    username VARCHAR(50) NOT NULL UNIQUE,        -- Unique login handle
    password VARCHAR(255) NOT NULL,              -- Account password
    full_name VARCHAR(100) NOT NULL,             -- Display name shown in menus & default advisor field
    role ENUM('ADMIN', 'ADVISOR') DEFAULT 'ADVISOR' -- Controls access to User Management CRUD
);

-- ----------------------------------------------------------------------------
-- 2. Students & Academic Assessments (Historical Training Data & Active Cohort)
--    Dual-purpose table distinguished by `record_type`:
--      - 'ACTIVE'     : Current semester students monitored for early intervention.
--      - 'HISTORICAL' : Past students with known `actual_outcome` (0 or 1) used
--                       to train & evaluate the Logistic Regression model.
-- ----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS students (
    student_id INT AUTO_INCREMENT PRIMARY KEY,
    matric_no VARCHAR(20) NOT NULL UNIQUE,       -- Student ID number (e.g., B032410101)
    full_name VARCHAR(100) NOT NULL,
    course VARCHAR(20) NOT NULL,                 -- Programme code (BAXI, BAXZ, BITP, BITS)
    cgpa DECIMAL(3,2) NOT NULL,                  -- Cumulative GPA (0.00 - 4.00)
    gpa DECIMAL(3,2) NOT NULL,                   -- Latest semester GPA (0.00 - 4.00)
    lab_assessment DECIMAL(5,2) NOT NULL,        -- Lab marks percentage (0.00 - 100.00)
    continuous_assess DECIMAL(5,2) NOT NULL,     -- Continuous assessment % (0.00 - 100.00)
    risk_score DECIMAL(5,2) DEFAULT 0.00,        -- Computed Hybrid AI Risk Score (0.00 - 100.00)
    risk_level ENUM('LOW', 'MEDIUM', 'HIGH') DEFAULT 'LOW', -- Tier assigned via thresholds
    record_type ENUM('ACTIVE', 'HISTORICAL') DEFAULT 'ACTIVE',
    actual_outcome TINYINT(1) DEFAULT NULL,      -- 0 = Safe/Passed, 1 = Failed/Probation (NULL for ACTIVE)
    advisor_id INT DEFAULT NULL,                 -- Assigned Academic Advisor (references users.user_id)
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    CONSTRAINT fk_students_advisor FOREIGN KEY (advisor_id) REFERENCES users(user_id) ON DELETE SET NULL
);

-- ----------------------------------------------------------------------------
-- 3. Early Intervention & Counseling Logs
--    Tracks advisor follow-ups for flagged students.
--    ON DELETE CASCADE: deleting a student automatically deletes their cases.
-- ----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS interventions (
    intervention_id INT AUTO_INCREMENT PRIMARY KEY,
    student_id INT NOT NULL,                     -- Links to students.student_id
    advisor_name VARCHAR(100) NOT NULL,
    action_plan VARCHAR(255) NOT NULL,
    counseling_notes TEXT,
    status ENUM('OPEN', 'IN_PROGRESS', 'RESOLVED') DEFAULT 'OPEN',
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    FOREIGN KEY (student_id) REFERENCES students(student_id) ON DELETE CASCADE
);

-- ----------------------------------------------------------------------------
-- 4. AI Model Weights, Logistic Regression Coefficients & Thresholds
--    Singleton configuration table (always stored at param_id = 1).
--      - w_*    : Feature weights for the Weighted Deficit Score (S_weighted)
--      - beta_* : Intercept (beta_0) & slopes (beta_1..5) for Logistic Regression
--      - *_threshold : Cutoffs separating LOW / MEDIUM / HIGH tiers
-- ----------------------------------------------------------------------------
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

-- ============================================================================
-- Seed Data: Users
-- ============================================================================
INSERT IGNORE INTO users (username, password, full_name, role) VALUES
('admin',    'admin123',   'Muhammad Aiman Alif Bin Zaizi Pikri', 'ADMIN'),
('advisor',  'advisor123', 'En. Ahmad Faiz Bin Rahman',           'ADVISOR'),
('advisor2', 'advisor123', 'Dr. Norazlina Binti Mohd Yasin',      'ADVISOR'),
('advisor3', 'advisor123', 'Pn. Siti Mariam Binti Abdullah',      'ADVISOR'),
('advisor4', 'advisor123', 'Ts. Dr. Mohd Hafiz Bin Osman',        'ADVISOR'),
('advisor5', 'advisor123', 'Dr. Tan Mei Ling',                    'ADVISOR');

-- ============================================================================
-- Seed Data: Default AI Parameters (param_id = 1)
-- ============================================================================
INSERT IGNORE INTO ai_parameters (
    param_id, w_cgpa, w_gpa, w_lab, w_ca, w_drop,
    beta_0, beta_1, beta_2, beta_3, beta_4, beta_5,
    med_threshold, high_threshold
) VALUES (
    1, 0.150, 0.200, 0.250, 0.300, 0.100,
    -2.5000, 1.2000, 1.8000, 2.1000, 2.4000, 1.5000,
    40.00, 70.00
);

-- ============================================================================
-- Seed Data: 20 HISTORICAL Student Records (ML Training Dataset)
-- actual_outcome: 0 = Safe/Passed, 1 = Failed/Probation
-- ============================================================================
INSERT IGNORE INTO students (
    matric_no, full_name, course, cgpa, gpa, lab_assessment, continuous_assess,
    risk_score, risk_level, record_type, actual_outcome
) VALUES
-- 10 Safe / Passed Historical Graduates & Seniors (actual_outcome = 0)
('B032110001', 'Aisyah Humaira Binti Zulkifli',     'BAXI', 3.85, 3.90, 92.00, 89.50, 10.00, 'LOW',    'HISTORICAL', 0),
('B032110002', 'Muhammad Danish Hakim Bin Roslan',  'BAXI', 3.62, 3.55, 86.00, 84.00, 15.00, 'LOW',    'HISTORICAL', 0),
('B032110003', 'Tan Wei Ming',                      'BITS', 3.48, 3.60, 88.50, 82.00, 16.00, 'LOW',    'HISTORICAL', 0),
('B032110004', 'Nurul Syafiqah Binti Azman',        'BAXZ', 3.30, 3.25, 79.00, 77.50, 22.00, 'LOW',    'HISTORICAL', 0),
('B032110005', 'Kavinesh A/L Subramaniam',          'BITP', 3.15, 3.10, 75.00, 74.00, 26.00, 'LOW',    'HISTORICAL', 0),
('B032110006', 'Siti Nurhaliza Binti Kamaruddin',   'BAXI', 3.74, 3.70, 90.00, 87.00, 12.00, 'LOW',    'HISTORICAL', 0),
('B032110007', 'Lee Jia Xin',                       'BAXZ', 3.40, 3.45, 81.00, 80.50, 19.00, 'LOW',    'HISTORICAL', 0),
('B032110008', 'Faris Iskandar Bin Razak',          'BITS', 2.95, 3.05, 72.00, 71.00, 30.00, 'LOW',    'HISTORICAL', 0),
('B032110009', 'Nadia Natasha Binti Hamid',         'BITP', 2.82, 2.90, 70.00, 68.50, 33.00, 'LOW',    'HISTORICAL', 0),
('B032110010', 'Harith Haikal Bin Shamsuddin',      'BAXI', 3.08, 3.00, 74.50, 72.00, 28.00, 'LOW',    'HISTORICAL', 0),

-- 10 Failed / Probation Historical Cases (actual_outcome = 1)
('B032110011', 'Amirul Mukminin Bin Salleh',        'BAXI', 1.75, 1.40, 38.00, 35.00, 82.00, 'HIGH',   'HISTORICAL', 1),
('B032110012', 'Chong Kah Wai',                     'BITP', 1.92, 1.55, 42.00, 39.00, 78.00, 'HIGH',   'HISTORICAL', 1),
('B032110013', 'Pravin Kumar A/L Rajan',            'BITS', 2.10, 1.65, 46.00, 41.50, 74.00, 'HIGH',   'HISTORICAL', 1),
('B032110014', 'Nurain Fatihah Binti Bakar',        'BAXZ', 1.60, 1.20, 31.00, 28.00, 88.00, 'HIGH',   'HISTORICAL', 1),
('B032110015', 'Syed Imran Bin Syed Ali',           'BAXI', 2.35, 1.60, 48.00, 44.00, 72.00, 'HIGH',   'HISTORICAL', 1),
('B032110016', 'Lim Zheng Hao',                     'BITP', 1.85, 1.45, 35.00, 40.00, 80.00, 'HIGH',   'HISTORICAL', 1),
('B032110017', 'Puteri Balqis Binti Omar',          'BAXZ', 2.25, 1.70, 50.00, 45.00, 70.00, 'HIGH',   'HISTORICAL', 1),
('B032110018', 'Haziq Irfan Bin Mazlan',            'BITS', 1.50, 1.15, 29.00, 32.00, 90.00, 'HIGH',   'HISTORICAL', 1),
('B032110019', 'Vigneswaran A/L Muthu',             'BAXI', 2.55, 1.75, 52.00, 46.50, 68.00, 'MEDIUM', 'HISTORICAL', 1),
('B032110020', 'Zulfadli Bin Yusof',                'BITP', 2.05, 1.60, 44.00, 42.00, 76.00, 'HIGH',   'HISTORICAL', 1);

-- ============================================================================
-- Seed Data: 15 ACTIVE Student Records (Current Cohort - Low, Medium, High)
-- ============================================================================
INSERT IGNORE INTO students (
    matric_no, full_name, course, cgpa, gpa, lab_assessment, continuous_assess,
    risk_score, risk_level, record_type, actual_outcome
) VALUES
-- Low Risk Profiles
('B032410101', 'Muhammad Aiman Alif Bin Zaizi Pikri', 'BAXI', 3.78, 3.82, 91.00, 88.50, 11.50, 'LOW', 'ACTIVE', NULL),
('B032410102', 'Nur Izzati Binti Mohd Noor',          'BAXI', 3.65, 3.60, 85.00, 84.00, 15.80, 'LOW', 'ACTIVE', NULL),
('B032410103', 'Wong Zhi Xuan',                       'BAXZ', 3.52, 3.58, 83.00, 81.50, 17.90, 'LOW', 'ACTIVE', NULL),
('B032410104', 'Dharshini A/P Selvam',                'BITS', 3.40, 3.35, 78.50, 79.00, 21.60, 'LOW', 'ACTIVE', NULL),
('B032410105', 'Adam Hakimi Bin Fauzi',               'BITP', 3.18, 3.22, 76.00, 74.50, 25.40, 'LOW', 'ACTIVE', NULL),

-- Medium Risk Profiles (including sudden GPA drop cases)
('B032410106', 'Siti Aishah Binti Sulaiman',          'BAXI', 2.78, 2.35, 62.00, 58.00, 46.20, 'MEDIUM', 'ACTIVE', NULL),
('B032410107', 'Ng Jun Jie',                          'BITP', 2.95, 2.15, 59.00, 55.50, 51.80, 'MEDIUM', 'ACTIVE', NULL),
('B032410108', 'Muhd Shahrul Nizam Bin Idris',        'BAXZ', 2.52, 2.40, 56.00, 53.00, 54.10, 'MEDIUM', 'ACTIVE', NULL),
('B032410109', 'Aina Sofia Binti Karim',              'BITS', 2.68, 2.25, 60.50, 57.00, 48.90, 'MEDIUM', 'ACTIVE', NULL),
('B032410110', 'Thivya A/P Ganesan',                  'BAXI', 2.45, 2.30, 55.00, 51.50, 56.70, 'MEDIUM', 'ACTIVE', NULL),

-- High Risk Profiles
('B032410111', 'Luqman Hakim Bin Ismail',             'BAXI', 1.88, 1.45, 39.00, 36.50, 79.40, 'HIGH', 'ACTIVE', NULL),
('B032410112', 'Goh Yong Sheng',                      'BITP', 1.72, 1.35, 34.00, 32.00, 84.60, 'HIGH', 'ACTIVE', NULL),
('B032410113', 'Nurul Huda Binti Mansor',             'BAXZ', 2.15, 1.50, 44.00, 41.00, 74.20, 'HIGH', 'ACTIVE', NULL),
('B032410114', 'Arvind Raj A/L Chandra',              'BITS', 1.65, 1.25, 31.50, 29.00, 87.30, 'HIGH', 'ACTIVE', NULL),
('B032410115', 'Wan Muhammad Iqbal Bin Wan Azmi',     'BAXI', 2.02, 1.55, 42.00, 38.00, 76.80, 'HIGH', 'ACTIVE', NULL);

-- ============================================================================
-- Seed Advisor Assignments for the 15 ACTIVE Cohort Students
-- Uses username lookups so assignments remain valid regardless of user_id.
-- Only fills rows where advisor_id IS NULL so manual reassignments are kept.
-- ============================================================================
UPDATE students s
JOIN users u ON u.username = 'advisor'
SET s.advisor_id = u.user_id
WHERE s.advisor_id IS NULL AND s.matric_no IN ('B032410101', 'B032410107', 'B032410112');

UPDATE students s
JOIN users u ON u.username = 'advisor2'
SET s.advisor_id = u.user_id
WHERE s.advisor_id IS NULL AND s.matric_no IN ('B032410102', 'B032410111', 'B032410114');

UPDATE students s
JOIN users u ON u.username = 'advisor3'
SET s.advisor_id = u.user_id
WHERE s.advisor_id IS NULL AND s.matric_no IN ('B032410103', 'B032410106', 'B032410113');

UPDATE students s
JOIN users u ON u.username = 'advisor4'
SET s.advisor_id = u.user_id
WHERE s.advisor_id IS NULL AND s.matric_no IN ('B032410104', 'B032410108', 'B032410115');

UPDATE students s
JOIN users u ON u.username = 'advisor5'
SET s.advisor_id = u.user_id
WHERE s.advisor_id IS NULL AND s.matric_no IN ('B032410105', 'B032410109', 'B032410110');

-- ============================================================================
-- Seed Data: 4 Sample Interventions for High & Medium Risk Active Students
-- Looks up each student's dynamic `student_id` via `matric_no`, and only
-- inserts if that student does not already have an intervention row.
-- ============================================================================
INSERT INTO interventions (student_id, advisor_name, action_plan, counseling_notes, status)
SELECT s.student_id, 'Dr. Norazlina Binti Mohd Yasin',
       'Mandatory Bi-Weekly Academic Coaching & Lab Remedial',
       'Student missed 3 lab sessions due to part-time work. Referred to peer tutoring and time-management clinic.',
       'IN_PROGRESS'
FROM students s
WHERE s.matric_no = 'B032410111'
  AND NOT EXISTS (SELECT 1 FROM interventions i WHERE i.student_id = s.student_id);

INSERT INTO interventions (student_id, advisor_name, action_plan, counseling_notes, status)
SELECT s.student_id, 'En. Ahmad Faiz Bin Rahman',
       'Urgent Probation Prevention Plan & Parent Notification',
       'Severe GPA drop from 1.72 to 1.35. Scheduled meeting with Course Coordinator and UTeM Counseling Unit.',
       'OPEN'
FROM students s
WHERE s.matric_no = 'B032410112'
  AND NOT EXISTS (SELECT 1 FROM interventions i WHERE i.student_id = s.student_id);

INSERT INTO interventions (student_id, advisor_name, action_plan, counseling_notes, status)
SELECT s.student_id, 'Dr. Norazlina Binti Mohd Yasin',
       'Continuous Assessment Recovery Workshop',
       'Low quiz and assignment scores (29%). Assigned structured study group and weekly checkpoint with lecturer.',
       'OPEN'
FROM students s
WHERE s.matric_no = 'B032410114'
  AND NOT EXISTS (SELECT 1 FROM interventions i WHERE i.student_id = s.student_id);

INSERT INTO interventions (student_id, advisor_name, action_plan, counseling_notes, status)
SELECT s.student_id, 'En. Ahmad Faiz Bin Rahman',
       'Mid-Semester Grade Drop Check-In',
       'CGPA remains 2.95 but current GPA fell to 2.15. Advised to rebalance workload and attend revision clinics.',
       'IN_PROGRESS'
FROM students s
WHERE s.matric_no = 'B032410107'
  AND NOT EXISTS (SELECT 1 FROM interventions i WHERE i.student_id = s.student_id);
