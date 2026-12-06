#ifndef CONSOLE_UTILS_H
#define CONSOLE_UTILS_H

/**
 * @file ConsoleUtils.h
 * @brief Header-only console UI, ANSI styling, string helpers, and validated input utilities.
 *
 * All functions are marked `inline` so this header can be included across multiple .cpp
 * translation units without causing multiple-definition linker errors (C++17 inline variables
 * are also used for the ANSI color constants).
 *
 * Key responsibilities:
 *   - Enabling Windows Virtual Terminal Processing so ANSI color codes render properly.
 *   - Formatting colored risk badges ([LOW RISK], [MEDIUM RISK], [HIGH RISK]) and status badges.
 *   - Providing safe, loop-validated console input readers (`readLine`, `readPassword`,
 *     `readInt`, `readDouble`, `readOptionalDouble`, `confirmAction`) that handle bad input
 *     and EOF gracefully without infinite `std::cin` loops.
 */

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

#ifdef _WIN32
// NOMINMAX prevents <windows.h> from defining `min` and `max` macros,
// which would otherwise break `std::min` and `std::max` from <algorithm>.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <conio.h>   // _getch() for unbuffered masked password input
#include <cstdio>    // _fileno()
#include <io.h>      // _isatty() to check if stdin is an interactive terminal vs piped file
#include <windows.h> // GetStdHandle, GetConsoleMode, SetConsoleMode
#endif

namespace ConsoleUI {

// ----------------------------------------------------------------------------
// ANSI Escape Sequences for Terminal Formatting
// ----------------------------------------------------------------------------
inline constexpr const char* RESET   = "\033[0m";  // Reset all attributes to terminal default
inline constexpr const char* BOLD    = "\033[1m";  // Bold / bright text
inline constexpr const char* DIM     = "\033[2m";  // Dim / faint text
inline constexpr const char* RED     = "\033[31m"; // Red foreground (High risk / errors)
inline constexpr const char* GREEN   = "\033[32m"; // Green foreground (Low risk / success)
inline constexpr const char* YELLOW  = "\033[33m"; // Yellow foreground (Medium risk / warnings)
inline constexpr const char* BLUE    = "\033[34m"; // Blue foreground (Subheaders)
inline constexpr const char* MAGENTA = "\033[35m"; // Magenta foreground (Admin role badge)
inline constexpr const char* CYAN    = "\033[36m"; // Cyan foreground (Headers / info)

/**
 * @brief Enables ANSI/VT100 escape sequence processing on Windows consoles.
 *        On non-Windows platforms (Linux/macOS), ANSI is natively supported so this is a no-op.
 */
inline void enableAnsiConsole() {
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE) {
        DWORD dwMode = 0;
        if (GetConsoleMode(hOut, &dwMode)) {
            // Turn on virtual terminal processing so "\033[31m" etc. render as colors
            dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
            SetConsoleMode(hOut, dwMode);
        }
    }
#endif
}

/**
 * @brief Removes leading and trailing whitespace characters from a string.
 * @param s Input string.
 * @return A new string with leading/trailing spaces, tabs, and newlines stripped.
 */
inline std::string trim(const std::string& s) {
    // Find first non-whitespace character from the front
    auto first = std::find_if_not(s.begin(), s.end(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    });
    // Find first non-whitespace character from the back using reverse iterators;
    // `.base()` converts a reverse_iterator back to a forward iterator.
    auto last = std::find_if_not(s.rbegin(), s.rend(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    }).base();
    if (first >= last) {
        return "";
    }
    return std::string(first, last);
}

/**
 * @brief Converts all ASCII characters in a string to uppercase.
 *        Note: Passing `s` by value creates a local copy that is transformed in-place.
 */
inline std::string toUpper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) {
        // Cast to unsigned char inside lambda to avoid UB with negative char values in std::toupper
        return static_cast<char>(std::toupper(ch));
    });
    return s;
}

/**
 * @brief Truncates text to at most `maxLen` characters, appending "..." if shortened.
 *        Used to keep fixed-width console tables neatly aligned.
 */
inline std::string truncateText(const std::string& s, std::size_t maxLen) {
    if (s.size() <= maxLen) {
        return s;
    }
    if (maxLen <= 3) {
        return s.substr(0, maxLen);
    }
    return s.substr(0, maxLen - 3) + "...";
}

/**
 * @brief Returns a color-coded ANSI badge string for a risk level ("HIGH", "MEDIUM", or "LOW").
 */
inline std::string riskBadge(const std::string& level) {
    std::string upper = toUpper(level);
    if (upper == "HIGH") {
        return std::string(BOLD) + RED + "[HIGH RISK]" + RESET;
    }
    if (upper == "MEDIUM") {
        return std::string(BOLD) + YELLOW + "[MEDIUM RISK]" + RESET;
    }
    return std::string(BOLD) + GREEN + "[LOW RISK]" + RESET;
}

/**
 * @brief Returns a color-coded ANSI badge string for an intervention case status.
 */
inline std::string statusBadge(const std::string& status) {
    std::string upper = toUpper(status);
    if (upper == "OPEN") {
        return std::string(RED) + "[OPEN]" + RESET;
    }
    if (upper == "IN_PROGRESS") {
        return std::string(YELLOW) + "[IN_PROGRESS]" + RESET;
    }
    if (upper == "RESOLVED") {
        return std::string(GREEN) + "[RESOLVED]" + RESET;
    }
    return "[" + upper + "]";
}

/**
 * @brief Prints a major section banner bordered by '=' lines.
 */
inline void printHeader(const std::string& title) {
    std::cout << "\n" << BOLD << CYAN
              << "================================================================================\n"
              << "  " << title << "\n"
              << "================================================================================\n"
              << RESET;
}

/**
 * @brief Prints a subsection banner bordered by '-' lines.
 */
inline void printSubHeader(const std::string& title) {
    std::cout << "\n" << BOLD << BLUE
              << "--- " << title << " -----------------------------------------------------\n"
              << RESET;
}

/**
 * @brief Reads a line of text from `std::cin`, trims whitespace, and retries if empty
 *        (unless `allowEmpty` is true). Handles EOF cleanly to avoid infinite loops when
 *        stdin is piped or closed.
 */
inline std::string readLine(const std::string& prompt, bool allowEmpty = false) {
    while (true) {
        std::cout << prompt;
        std::string line;
        if (!std::getline(std::cin, line)) {
            if (std::cin.eof()) {
                std::cout << "\nInput stream closed.\n";
                return "";
            }
            // Recover from non-EOF stream error flags and retry
            std::cin.clear();
            continue;
        }
        std::string trimmed = trim(line);
        if (!trimmed.empty() || allowEmpty) {
            return trimmed;
        }
        std::cout << RED << "  Input cannot be empty. Please try again.\n" << RESET;
    }
}

/**
 * @brief Reads a password from the user, masking characters with '*' on interactive Windows terminals.
 *
 * If stdin is redirected from a file or pipe (detected via `_isatty`), falls back to `readLine`
 * so automated test scripts piped into the executable still work cleanly.
 */
inline std::string readPassword(const std::string& prompt, bool allowEmpty = false) {
#ifdef _WIN32
    // Non-interactive stdin (e.g., piped input during testing) cannot use _getch()
    if (_isatty(_fileno(stdin)) == 0) {
        return readLine(prompt, allowEmpty);
    }

    while (true) {
        std::cout << prompt << std::flush;
        std::string pwd;
        while (true) {
            int ch = _getch(); // Read a single keypress without echoing it to screen
            if (ch == 0 || ch == 224) {
                // Extended keys (arrow keys, function keys) send a two-byte sequence: 0/224 + scan code
                (void)_getch();
                continue;
            }
            if (ch == '\r' || ch == '\n') {
                // Enter key ends password entry
                std::cout << '\n';
                break;
            }
            if (ch == 3) {
                // ASCII 3 = Ctrl+C interrupt character
                std::cout << '\n';
                return "";
            }
            if (ch == 8 || ch == 127) {
                // Backspace (8) or Delete (127): remove last character and erase its '*' visually
                if (!pwd.empty()) {
                    pwd.pop_back();
                    std::cout << "\b \b" << std::flush; // Move back, overwrite '*' with space, move back
                }
                continue;
            }
            // Accept printable ASCII characters (space 32 through tilde 126)
            if (ch >= 32 && ch <= 126) {
                pwd.push_back(static_cast<char>(ch));
                std::cout << '*' << std::flush;
            }
        }
        if (!pwd.empty() || allowEmpty) {
            return pwd;
        }
        std::cout << RED << "  Password cannot be empty. Please try again.\n" << RESET;
    }
#else
    return readLine(prompt, allowEmpty);
#endif
}

/**
 * @brief Prompts until the user enters a valid integer strictly within [minVal, maxVal].
 *        Uses `std::stoi` with index checking to reject partial numbers like "12abc".
 */
inline int readInt(const std::string& prompt, int minVal, int maxVal) {
    while (true) {
        std::string raw = readLine(prompt, false);
        if (raw.empty() && std::cin.eof()) {
            return minVal;
        }
        try {
            std::size_t idx = 0;
            int val = std::stoi(raw, &idx);
            // Ensure the entire trimmed string was consumed as an integer (no trailing junk)
            if (idx != raw.size()) {
                throw std::invalid_argument("Trailing characters");
            }
            if (val < minVal || val > maxVal) {
                std::cout << RED << "  Value must be between " << minVal
                          << " and " << maxVal << ".\n" << RESET;
                continue;
            }
            return val;
        } catch (...) {
            std::cout << RED << "  Invalid integer. Enter a number between "
                      << minVal << " and " << maxVal << ".\n" << RESET;
        }
    }
}

/**
 * @brief Prompts until the user enters a finite floating-point number within [minVal, maxVal].
 *        Rejects NaN/Inf (`std::isfinite`) and trailing non-numeric characters.
 */
inline double readDouble(const std::string& prompt, double minVal, double maxVal) {
    while (true) {
        std::string raw = readLine(prompt, false);
        if (raw.empty() && std::cin.eof()) {
            return minVal;
        }
        try {
            std::size_t idx = 0;
            double val = std::stod(raw, &idx);
            if (idx != raw.size() || !std::isfinite(val)) {
                throw std::invalid_argument("Invalid double");
            }
            if (val < minVal || val > maxVal) {
                std::cout << RED << "  Value must be between " << std::fixed
                          << std::setprecision(2) << minVal << " and " << maxVal << ".\n" << RESET;
                continue;
            }
            return val;
        } catch (...) {
            std::cout << RED << "  Invalid number. Enter a value between "
                      << std::fixed << std::setprecision(2) << minVal
                      << " and " << maxVal << ".\n" << RESET;
        }
    }
}

/**
 * @brief Like `readDouble`, but pressing [Enter] (empty input) returns `defaultVal`.
 *        Used in Update and What-If Simulator forms so users can keep existing values easily.
 */
inline double readOptionalDouble(const std::string& prompt, double minVal, double maxVal, double defaultVal) {
    while (true) {
        std::string raw = readLine(prompt, true);
        if (raw.empty()) {
            return defaultVal;
        }
        try {
            std::size_t idx = 0;
            double val = std::stod(raw, &idx);
            if (idx != raw.size() || !std::isfinite(val)) {
                throw std::invalid_argument("Invalid double");
            }
            if (val < minVal || val > maxVal) {
                std::cout << RED << "  Value must be between " << std::fixed
                          << std::setprecision(2) << minVal << " and " << maxVal << ".\n" << RESET;
                continue;
            }
            return val;
        } catch (...) {
            std::cout << RED << "  Invalid number. Press Enter to keep current value or enter ["
                      << minVal << " - " << maxVal << "].\n" << RESET;
        }
    }
}

/**
 * @brief Prompts for a Yes/No confirmation (`Y`/`YES` or `N`/`NO`).
 * @return true for Yes, false for No (or EOF).
 */
inline bool confirmAction(const std::string& prompt) {
    while (true) {
        std::string ans = toUpper(readLine(prompt + " (Y/N): ", false));
        if (std::cin.eof()) {
            return false;
        }
        if (ans == "Y" || ans == "YES") {
            return true;
        }
        if (ans == "N" || ans == "NO") {
            return false;
        }
        std::cout << RED << "  Please enter Y or N.\n" << RESET;
    }
}

/**
 * @brief Pauses execution until the user presses [Enter] (skipped automatically on EOF).
 */
inline void pauseScreen() {
    if (std::cin.eof()) {
        return;
    }
    std::cout << DIM << "\nPress [Enter] to continue..." << RESET;
    std::string dummy;
    std::getline(std::cin, dummy);
}

} // namespace ConsoleUI

#endif // CONSOLE_UTILS_H
