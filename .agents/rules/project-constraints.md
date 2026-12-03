# Project Technical Constraints (BAXU 2913 – Workshop 1)

All code and modifications in this workspace MUST strictly obey the following constraints:

1. **Programming Language:** Pure **C++17** (`-std=c++17`) ONLY.
   - Do NOT use Python, Java, C#, or external machine learning libraries (`scikit-learn`, `pandas`, `TensorFlow`, etc.).
   - Implement all ML (Logistic Regression with Batch Gradient Descent) and statistical calculations natively using the C++17 Standard Library (`<cmath>`, `<vector>`, `<algorithm>`, `<numeric>`).

2. **Database:** **MySQL / MariaDB** ONLY via XAMPP (`127.0.0.1`, port `3306`, user `root`, empty password `""`, database `academic_risk_db`).
   - Connect via the native C client API (`<mysql.h>`) linked with `-lmariadb`.
   - Escape all string inputs with `mysql_real_escape_string` to prevent SQL injection.
   - Do NOT replace the primary database with SQLite or flat files (CSV export via `<fstream>` is for reporting only).

3. **Toolchain & Build:** Windows with MSYS2 UCRT64 (`g++` and `mingw-w64-ucrt-x86_64-libmariadbclient`).
   - Compile with:
     `g++ -std=c++17 main.cpp src/*.cpp -Iinclude -IC:/msys64/ucrt64/include/mariadb -lmariadb -o AcademicRiskSystem.exe`

4. **User Interface:** Clean, structured, interactive Console/Terminal UI using `<iostream>`, `<iomanip>`, and ANSI escape codes for `[LOW RISK]`, `[MEDIUM RISK]`, and `[HIGH RISK]` badges, with full `std::cin` input validation to prevent infinite input loops.
