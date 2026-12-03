#ifndef CONSOLE_UTILS_H
#define CONSOLE_UTILS_H

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <conio.h>
#include <cstdio>
#include <io.h>
#include <windows.h>
#endif

namespace ConsoleUI {

inline constexpr const char* RESET   = "\033[0m";
inline constexpr const char* BOLD    = "\033[1m";
inline constexpr const char* DIM     = "\033[2m";
inline constexpr const char* RED     = "\033[31m";
inline constexpr const char* GREEN   = "\033[32m";
inline constexpr const char* YELLOW  = "\033[33m";
inline constexpr const char* BLUE    = "\033[34m";
inline constexpr const char* MAGENTA = "\033[35m";
inline constexpr const char* CYAN    = "\033[36m";

inline void enableAnsiConsole() {
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE) {
        DWORD dwMode = 0;
        if (GetConsoleMode(hOut, &dwMode)) {
            dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
            SetConsoleMode(hOut, dwMode);
        }
    }
#endif
}

inline std::string trim(const std::string& s) {
    auto first = std::find_if_not(s.begin(), s.end(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    });
    auto last = std::find_if_not(s.rbegin(), s.rend(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    }).base();
    if (first >= last) {
        return "";
    }
    return std::string(first, last);
}

inline std::string toUpper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) {
        return static_cast<char>(std::toupper(ch));
    });
    return s;
}

inline std::string truncateText(const std::string& s, std::size_t maxLen) {
    if (s.size() <= maxLen) {
        return s;
    }
    if (maxLen <= 3) {
        return s.substr(0, maxLen);
    }
    return s.substr(0, maxLen - 3) + "...";
}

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

inline void printHeader(const std::string& title) {
    std::cout << "\n" << BOLD << CYAN
              << "================================================================================\n"
              << "  " << title << "\n"
              << "================================================================================\n"
              << RESET;
}

inline void printSubHeader(const std::string& title) {
    std::cout << "\n" << BOLD << BLUE
              << "--- " << title << " -----------------------------------------------------\n"
              << RESET;
}

inline std::string readLine(const std::string& prompt, bool allowEmpty = false) {
    while (true) {
        std::cout << prompt;
        std::string line;
        if (!std::getline(std::cin, line)) {
            if (std::cin.eof()) {
                std::cout << "\nInput stream closed.\n";
                return "";
            }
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

inline std::string readPassword(const std::string& prompt, bool allowEmpty = false) {
#ifdef _WIN32
    if (_isatty(_fileno(stdin)) == 0) {
        return readLine(prompt, allowEmpty);
    }

    while (true) {
        std::cout << prompt << std::flush;
        std::string pwd;
        while (true) {
            int ch = _getch();
            if (ch == 0 || ch == 224) {
                (void)_getch(); // Consume extended key code (arrows, F-keys)
                continue;
            }
            if (ch == '\r' || ch == '\n') {
                std::cout << '\n';
                break;
            }
            if (ch == 3) { // Ctrl+C
                std::cout << '\n';
                return "";
            }
            if (ch == 8 || ch == 127) { // Backspace
                if (!pwd.empty()) {
                    pwd.pop_back();
                    std::cout << "\b \b" << std::flush;
                }
                continue;
            }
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

inline int readInt(const std::string& prompt, int minVal, int maxVal) {
    while (true) {
        std::string raw = readLine(prompt, false);
        if (raw.empty() && std::cin.eof()) {
            return minVal;
        }
        try {
            std::size_t idx = 0;
            int val = std::stoi(raw, &idx);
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
