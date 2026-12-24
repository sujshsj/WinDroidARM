#pragma once

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>

namespace wtest {

inline int& Failures() {
    static int f = 0;
    return f;
}

inline int& Checks() {
    static int c = 0;
    return c;
}

inline void Check(bool cond, const char* expr, const char* file, int line) {
    ++Checks();
    if (!cond) {
        ++Failures();
        std::cerr << "[FAIL] " << file << ":" << line << " -> " << expr << "\n";
    }
}

inline void CheckNear(double a, double b, double eps, const char* expr, const char* file, int line) {
    ++Checks();
    if (std::fabs(a - b) > eps) {
        ++Failures();
        std::cerr << "[FAIL] " << file << ":" << line << " -> " << expr
                  << " (" << a << " vs " << b << ")\n";
    }
}

inline int Summary(const char* suiteName) {
    if (Failures() == 0) {
        std::cout << "[PASS] " << suiteName << " (" << Checks() << " checks)\n";
        return 0;
    }
    std::cerr << "[FAIL] " << suiteName << " (" << Failures() << "/" << Checks() << " failed)\n";
    return 1;
}

} // namespace wtest

#define W_CHECK(expr) ::wtest::Check((expr), #expr, __FILE__, __LINE__)
#define W_CHECK_NEAR(a, b, eps) ::wtest::CheckNear((a), (b), (eps), #a " ~= " #b, __FILE__, __LINE__)
