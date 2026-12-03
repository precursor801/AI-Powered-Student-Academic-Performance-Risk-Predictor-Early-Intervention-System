# Bug & Change Log

This file tracks bugs encountered and changes made in the **AI-Powered Student Academic Performance Risk Predictor & Early Intervention System** workspace.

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
