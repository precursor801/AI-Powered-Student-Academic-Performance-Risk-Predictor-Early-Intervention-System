# Bug & Change Log

This file tracks bugs encountered and changes made in the **AI-Powered Student Academic Performance Risk Predictor & Early Intervention System** workspace.

---

## 2026-12-07 — Fix Institution Acronym Typo (`FAICS` -> `FAIX`) Across Code & Documentation

### Motivation
Corrected the UTeM faculty acronym from `FAICS` to `FAIX` in the startup title banner and project documentation.

### Changes Made
- **`main.cpp`** (line 148): Updated startup banner from `UTeM FAICS` to `UTeM FAIX`.
- **`schema.sql`** (line 4): Updated header comment from `(UTeM FAICS)` to `(UTeM FAIX)`.
- **`antigravity_project_handoff_document.md`** (line 9): Updated institution line from `(FAICS)` to `(FAIX)`.

- **`AcademicRiskSystem.exe`**:
  - Rebuilt with `g++ -std=c++17 -Wall -Wextra main.cpp src/*.cpp -Iinclude -IC:/msys64/ucrt64/include/mariadb -lmariadb -o AcademicRiskSystem.exe`.

### Verification
- Searched entire workspace (`AcademicRiskSystem.exe` and `.git` excluded): `Remaining FAICS matches: 0`.
- Rebuilt `AcademicRiskSystem.exe` with `g++ -std=c++17 -Wall -Wextra` (`exit code 0`, zero warnings) and confirmed the startup banner outputs `Course: BAXU 2913 - Workshop 1 | UTeM FAIX`.

---

## 2026-12-07 — Friendly Partial-Match Hints on Student Search Prompts (Module 2.2)

### Motivation
Users may assume they have to type a full name or full matric number when searching. Adding a warm, single-line partial-match tip reassures users that a few letters or digits (e.g., `"Amirul"`, `"Faiz"`, or `"114"`) are enough.

### Changes Made
- **`src/StudentManager.cpp`**:
  - Updated `[2] Quick Search Student` in `StudentManager::viewAndSearchStudents()` and `[Q]` live text filter in `StudentManager::browseActiveStudents()` to display:
    `Tip: Partial match works! Just enter a few letters or digits (e.g. "Amirul", "Faiz", or "114").`
    followed by concise `Search (Matric / Name / Advisor): ` / `Filter (Matric / Name / Advisor, Enter to clear): ` prompts.

- **`AcademicRiskSystem.exe`**:
  - Rebuilt with `g++ -std=c++17 -Wall -Wextra main.cpp src/*.cpp -Iinclude -IC:/msys64/ucrt64/include/mariadb -lmariadb -o AcademicRiskSystem.exe`.

### Verification
- Compiled `AcademicRiskSystem.exe` with zero warnings/errors (`exit code 0`).
- Verified `[2] Quick Search` (`"Faiz"` → `7` matches) and `2.2.1` `[Q]` (`"114"` → `1` match) against local XAMPP MySQL (`academic_risk_db`).

---

## 2026-12-07 — Interactive Active Cohort Browser in Module 2.2 (Option A)

### Motivation
`2.2 View / Search Student Records` previously listed 6 separate one-shot menu options that repeated "ACTIVE Students", could not combine filters with custom sort orders (e.g., HIGH-risk students sorted by Advisor), and forced extra menu round-trips to change views or inspect a student.

### Changes Made
- **`include/StudentManager.h`**:
  - Declared `StudentManager::browseActiveStudents()`.
- **`src/StudentManager.cpp`**:
  - Simplified `StudentManager::viewAndSearchStudents()` (`2.2`) to 3 focused choices:
    - `[1] Browse Active Students   (Interactive Sort / Filter / Inspect)`
    - `[2] Quick Search Student     (Matric No, Name, or Advisor)`
    - `[3] View Historical Dataset  (ML Training Records)`
  - Implemented `StudentManager::browseActiveStudents()` (`2.2.1 Active Cohort Browser`) with a live status bar and interactive toolbar supporting any combination of:
    - `[S]` Sort (`Risk Score High->Low`, `Academic Advisor A->Z`, `Student Name A->Z`, `CGPA High->Low`, `Matric No A->Z`).
    - `[T]` Filter by Risk Tier (`ALL`, `HIGH`, `MEDIUM`, `LOW`).
    - `[A]` Filter by Academic Advisor (`ALL`, `Unassigned`, or any registered `ADVISOR`).
    - `[Q]` Live text filter across `matric_no`, `full_name`, and `advisor_name`.
    - `[I]` Inspect a student's full profile and `d1..d5` AI Risk Breakdown without leaving the browser.
    - `[R]` Reset all filters/sort to defaults, and `[0]` Back directly to Module 2.0 (skipping redundant `pauseScreen()` prompts on exit).
- **`AcademicRiskSystem.exe`**:
  - Rebuilt with `g++ -std=c++17 -Wall -Wextra main.cpp src/*.cpp -Iinclude -IC:/msys64/ucrt64/include/mariadb -lmariadb -o AcademicRiskSystem.exe`.

### Verification
- Compiled with zero warnings/errors (`exit code 0`).
- Verified end-to-end on branch `dev` against local XAMPP MySQL (`academic_risk_db`):
  - Entered `2.2.1 Active Cohort Browser` (`36` records), combined `[T]` (`HIGH` -> `11` records) + `[S]` (`Academic Advisor A->Z`) + `[A]` (`Dr. Norazlina Binti Mohd Yasin` -> `3` records), inspected `B032410114` (`[I]`), reset (`[R]` -> `36` records), filtered live via `[Q]` (`"Tan"` -> `8` records), and exited cleanly with `[0]`.

---

## 2026-12-06 — Admin Special Access to View Advisor Passwords (Module 1.1)

### Motivation
Allow `ADMIN`-tier users to look up Academic Advisor login credentials when assisting advisors, without exposing passwords in the general user list or to `ADVISOR`-tier accounts.

### Changes Made
- **`include/UserManager.h`** (`UserManager::viewAdvisorPasswords`):
  - Declared the admin-only advisor password lookup method.
- **`src/UserManager.cpp`**:
  - Implemented `UserManager::viewAdvisorPasswords(const UserSession& session)`:
    - Enforces an `ADMIN` role check and requires the logged-in admin to re-enter their own password via `Database::authenticateUser()` before revealing credentials.
    - Queries `SELECT user_id, username, full_name, password FROM users WHERE role = 'ADVISOR' ORDER BY user_id ASC` (excluding `ADMIN` passwords).
  - Updated `UserManager::runMenu()` to expose `[6] View Advisor Passwords (Admin Special Access)` exclusively to `ADMIN` users (`maxOpt = 6` for `ADMIN`, `maxOpt = 1` for `ADVISOR`).
- **`AcademicRiskSystem.exe`**:
  - Rebuilt with `g++ -std=c++17 -Wall -Wextra main.cpp src/*.cpp -Iinclude -IC:/msys64/ucrt64/include/mariadb -lmariadb -o AcademicRiskSystem.exe`.

### Verification
- Compiled with zero warnings/errors (`exit code 0`).
- Verified against local XAMPP MySQL (`academic_risk_db`):
  - Logged in as `admin`: `[6]` rejected an incorrect password (`Incorrect admin password. Access denied.`) and, with the correct admin password, displayed all 5 `ADVISOR` accounts and their passwords.
  - Logged in as `advisor2` (`ADVISOR`): `[6]` is hidden and rejected (`Value must be between 0 and 1.`).

---

## 2026-12-06 — Add Multiple Academic Advisors & Student Sorting/Filtering by Advisor (Modules 2.0, 4.0, 5.0)

### Motivation
Expand the system beyond a single default advisor account so students can be assigned to individual Academic Advisors, sorted/filtered by advisor, and summarized by advisor workload and risk distribution.

### Changes Made
- **`schema.sql` & Live MySQL (`academic_risk_db`)**:
  - Added `advisor_id INT DEFAULT NULL` with `CONSTRAINT fk_students_advisor FOREIGN KEY (advisor_id) REFERENCES users(user_id) ON DELETE SET NULL` to `students`.
  - Seeded 4 additional `ADVISOR` accounts (`advisor2` `Dr. Norazlina Binti Mohd Yasin`, `advisor3` `Pn. Siti Mariam Binti Abdullah`, `advisor4` `Ts. Dr. Mohd Hafiz Bin Osman`, `advisor5` `Dr. Tan Mei Ling`, password `advisor123`) alongside `advisor` (`En. Ahmad Faiz Bin Rahman`).
  - Distributed active seed students across the 5 advisors.
- **`include/Database.h`**, **`src/Database.cpp`**, **`main.cpp`**:
  - Added `Database::ensureSchemaUpdates()` called after connecting on startup to check `INFORMATION_SCHEMA.COLUMNS` and automatically add `students.advisor_id` (and `fk_students_advisor`) on older databases.
- **`include/StudentManager.h`** & **`src/StudentManager.cpp`**:
  - Added `AdvisorOption` struct and `advisorId` / `advisorName` fields on `StudentRecord` via `LEFT JOIN users u ON s.advisor_id = u.user_id`.
  - Added `fetchAdvisors()` and `promptSelectAdvisor()` for assigning/updating a student's advisor in `addStudent()` (`2.1`) and `updateStudent()` (`2.3`).
  - Expanded `viewAndSearchStudents()` (`2.2`) with:
    - `[2] View All ACTIVE Students (Sorted by Academic Advisor, then Risk Score)` (assigned advisors A–Z, `Unassigned` last, sorted by `risk_score DESC` within each advisor).
    - `[3] Filter ACTIVE Students by Academic Advisor`.
    - `[5] Search by Matric No, Name, or Advisor`.
  - Added an `Advisor` column to `printStudentTable()` and `Academic Advisor` field to `printStudentDetails()`.
  - Updated `importStudentsFromFile()` (`2.5`) to accept an optional 10th `advisor` column (matching `user_id`, `username`, or `full_name`) while keeping 7–9 column files compatible.
- **`src/ReportGenerator.cpp`** & **`src/InterventionManager.cpp`**:
  - Added a `Breakdown by Academic Advisor` table to `displayCohortSummaryAndCharts()` (`5.1`) and an `Academic_Advisor` column to `exportCohortReportCsv()` (`5.2`).
  - Displayed the student's `Assigned Advisor` in `InterventionManager::createInterventionForStudent()`.
- **`AcademicRiskSystem.exe`**:
  - Rebuilt with `g++ -std=c++17 -Wall -Wextra`.

### Verification
- Compiled with zero warnings/errors (`exit code 0`).
- Tested `advisor2` login, sorting all 36 `ACTIVE` students by Academic Advisor + Risk Score, filtering by advisor (`7` advisees), viewing the `Breakdown by Academic Advisor` dashboard (`7` students per advisor + `1` Unassigned), adding/updating/deleting a temporary student with advisor assignment, and exporting CSV with the `Academic_Advisor` column.

---

## 2026-12-03 — Extensive Educational Code Comments Across Codebase

### Changes Made
- Added file-level, class/struct, function/method, and inline explanatory comments across `main.cpp`, `schema.sql`, all headers in `include/`, and all source files in `src/` without altering program logic.

### Verification
- Recompiled with `g++ -std=c++17 -Wall -Wextra` (`exit code 0`, zero warnings).

---

## 2026-11-28 — Add Batch Student Import from `.txt` / `.csv` Files (Module 2.0)

### Motivation
Entering students one by one through the interactive prompt in `StudentManager::addStudent()` is slow when onboarding a cohort or loading historical records.

### Changes Made
- **`include/StudentManager.h`** (`StudentManager::importStudentsFromFile`, line 37):
  - Declared the new batch import member function.
- **`src/StudentManager.cpp`**:
  - Added delimiter parsing and strict validation helpers (`parseDelimitedRecord`, `splitCsvLine`, `splitByDelimiter`, `parseStrictDouble`, `parseStrictInt`, `isHeaderRow`, `parseStudentImportRow`, `writeSampleImportFile`) supporting comma (with quoted CSV fields), pipe (`|`), semicolon (`;`), and tab (`\t`) delimiters, UTF-8 BOM, blank lines, `#` / `//` comments, and auto-detected header rows.
  - Implemented `StudentManager::importStudentsFromFile()` (`2.5 Batch Import Students from File (.txt / .csv)`):
    - Validates `matric_no`, `full_name`, `course`, `cgpa` (`0.00–4.00`), `gpa` (`0.00–4.00`), `lab_assessment` (`0.0–100.0`), `continuous_assess` (`0.0–100.0`), optional `record_type` (`ACTIVE`/`HISTORICAL`), and `actual_outcome` (`0`/`1` for `HISTORICAL`).
    - Evaluates each valid record via `RiskEngine::evaluate()`, displays line-numbered error/duplicate skips and a preview table via `printStudentTable()`, and lets the user skip or update existing `matric_no` records.
    - Wraps database inserts/updates in a MySQL transaction (`START TRANSACTION` / `COMMIT` / `ROLLBACK`) with `db_.escapeString(...)` escaping, and offers to generate a sample template when the specified file does not exist.
  - Updated `StudentManager::runMenu()` to expose `[5] Batch Import Students from File (.txt / .csv)`.
- **`AcademicRiskSystem.exe`**:
  - Rebuilt with `g++ -std=c++17 -Wall -Wextra main.cpp src/*.cpp -Iinclude -IC:/msys64/ucrt64/include/mariadb -lmariadb -o AcademicRiskSystem.exe`.

### Verification
- Compiled with zero warnings/errors (`exit code 0`).
- Ran end-to-end tests against local XAMPP MySQL (`academic_risk_db`) using a mixed-delimiter `.txt` test file (comma, pipe, tab, semicolon, UTF-8 BOM, header row, `#` comment, invalid CGPA, and in-file duplicate): verified `Inserted: 4`, `Invalid lines: 2`, search visibility, and `[2] Update existing` (`Updated: 4`), then cleaned up the temporary test file and rows.

---

## 2026-11-28 — Fix MySQL/MariaDB TLS/SSL Connection Error Against Local XAMPP

### Symptom / Bug
Running `AcademicRiskSystem.exe` while XAMPP Apache and MySQL (`127.0.0.1:3306`, `academic_risk_db`) were running failed at startup with:
```text
[ERROR] Could not connect to MySQL: TLS/SSL error: SSL is required, but the server does not support it
```

### Root Cause
- The MSYS2 UCRT64 build environment uses **MariaDB Connector/C `3.4.8`** (`C:\msys64\ucrt64\include\mariadb\mariadb_version.h`).
- Starting in the 3.4.x series, MariaDB Connector/C enforces TLS/SSL by default on client connections.
- XAMPP's local MySQL/MariaDB server on Windows does not have TLS/SSL enabled by default, causing `mysql_real_connect()` in `Database::connect()` to reject the unencrypted localhost connection.

### Changes Made
- **`src/Database.cpp`** (`Database::connect`, lines 58–61):
  - After `mysql_init(nullptr)` succeeds and before `mysql_real_connect(...)`, disabled SSL enforcement and server certificate verification via `mysql_options()`:
    ```cpp
    my_bool disableSsl = 0;
    mysql_options(conn_, MYSQL_OPT_SSL_ENFORCE, &disableSsl);
    mysql_options(conn_, MYSQL_OPT_SSL_VERIFY_SERVER_CERT, &disableSsl);
    ```
- **`AcademicRiskSystem.exe`**:
  - Rebuilt with `g++ -std=c++17 main.cpp src/*.cpp -Iinclude -IC:/msys64/ucrt64/include/mariadb -lmariadb -o AcademicRiskSystem.exe`.

### Verification
- Ran `.\AcademicRiskSystem.exe` with piped empty input; observed `[OK] Connected to MySQL database 'academic_risk_db'.` and progression to the `SYSTEM AUTHENTICATION` login prompt.
