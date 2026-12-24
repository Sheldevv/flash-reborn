#pragma once

#include <cmath>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include <cstdlib>

namespace fbrtest {

struct TestCase {
    std::string name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int& failureCount() {
    static int failures = 0;
    return failures;
}

struct CheckFailure {
    std::string message;
};

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

inline void reportFailure(const char* file, int line, const std::string& message);

template <typename T, typename = void>
struct IsStreamable : std::false_type {};

template <typename T>
struct IsStreamable<T, std::void_t<decltype(std::declval<std::ostream&>() << std::declval<const T&>())>>
    : std::true_type {};

template <typename A, typename B>
inline void checkEqual(const A& a, const B& b, const char* exprA, const char* exprB, const char* file, int line) {
    if (a == b) return;
    std::ostringstream os;
    os << "CHECK_EQ failed: " << exprA << " == " << exprB;
    if constexpr (IsStreamable<A>::value && IsStreamable<B>::value) {
        os << " (got " << a << " vs " << b << ")";
    }
    reportFailure(file, line, os.str());
}

inline void reportFailure(const char* file, int line, const std::string& message) {
    ++failureCount();
    std::cerr << "  FAIL " << file << ":" << line << ": " << message << "\n";
}

inline int runAll(const char* suiteName) {
    int failedTests = 0;
    for (auto& test : registry()) {
        int before = failureCount();
        try {
            test.fn();
        } catch (const CheckFailure& failure) {
            reportFailure("<test>", 0, failure.message);
        } catch (const std::exception& e) {
            reportFailure("<test>", 0, std::string("unhandled exception: ") + e.what());
        }
        bool ok = failureCount() == before;
        if (!ok) ++failedTests;
        std::cout << (ok ? "  ok   " : "  FAIL ") << test.name << "\n";
    }
    std::cout << suiteName << ": " << (registry().size() - failedTests) << "/" << registry().size()
              << " tests passed\n";
    return failedTests == 0 ? 0 : 1;
}

} // namespace fbrtest

#define FBR_TEST(name)                                                             \
    static void test_##name();                                                     \
    static fbrtest::Registrar registrar_##name(#name, test_##name);                \
    static void test_##name()

#define CHECK(cond)                                                                \
    do {                                                                           \
        if (!(cond)) fbrtest::reportFailure(__FILE__, __LINE__, "CHECK failed: " #cond); \
    } while (0)

#define REQUIRE(cond)                                                              \
    do {                                                                           \
        if (!(cond)) {                                                             \
            fbrtest::reportFailure(__FILE__, __LINE__, "REQUIRE failed: " #cond);  \
            throw fbrtest::CheckFailure{#cond};                                    \
        }                                                                          \
    } while (0)

#define CHECK_EQ(a, b)                                                             \
    do {                                                                           \
        auto&& valueA = (a);                                                       \
        auto&& valueB = (b);                                                       \
        fbrtest::checkEqual(valueA, valueB, #a, #b, __FILE__, __LINE__);           \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                      \
    do {                                                                           \
        double valueA = static_cast<double>(a);                                    \
        double valueB = static_cast<double>(b);                                    \
        if (std::abs(valueA - valueB) > static_cast<double>(eps)) {                \
            std::ostringstream os;                                                 \
            os << "CHECK_NEAR failed: " #a " ~ " #b " (got " << valueA << " vs " << valueB << ")"; \
            fbrtest::reportFailure(__FILE__, __LINE__, os.str());                  \
        }                                                                          \
    } while (0)

#define FBR_TEST_MAIN(suiteName) int main() { return fbrtest::runAll(suiteName); }
