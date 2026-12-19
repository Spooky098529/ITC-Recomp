// The unit tests' framework (docs/archived_docs/unit-tests.md, "Writing a case"): tests
// registered by TEST(name), checks that report and go on, a report per test,
// and the run's exit status (non-zero when any check failed).
//
//   TEST(steering_smoothed_two_halves) {
//     CHECK_NEAR(a, b, 1e-6, "steering_smoothed");
//     CHECK_EQ_BITS(x, y, "rpm");
//     CHECK(h->gear == 2, "the gear");
//   }
//
// The test executable takes test name filters on its command line (a test
// runs when its name contains any of them; none: every test), and --list.

#pragma once

#include <cstdint>
#include <string>

namespace unit_tests {

using TestFunction = void (*)();

// Registers a test (TEST's static object does it).
struct Registrar {
  Registrar(const char* name, const char* file, int line, TestFunction function);
};

// A check's result (the macros call these). `what` names the quantity.
void CheckNear(double a, double b, double tolerance, const std::string& what, const char* file,
               int line);
void CheckEqBits(double a, double b, const std::string& what, const char* file, int line);
void CheckEqBits(float a, float b, const std::string& what, const char* file, int line);
void CheckEqU64(uint64_t a, uint64_t b, const std::string& what, const char* file, int line);
void CheckTrue(bool ok, const std::string& what, const char* file, int line);
// A failure with a message (a comparison helper's).
void Fail(const std::string& message, const char* file, int line);
// A note printed under the current test (shown with -v, or when it fails).
void Note(const std::string& message);

// Runs the registered tests (main's job): returns the exit status.
int RunTests(int argc, char** argv);

}  // namespace unit_tests

#define ITC_UT_CONCAT2(a, b) a##b
#define ITC_UT_CONCAT(a, b) ITC_UT_CONCAT2(a, b)

#define TEST(name)                                                                    \
  static void ITC_UT_CONCAT(unit_test_, name)();                                      \
  static const ::unit_tests::Registrar ITC_UT_CONCAT(unit_test_registrar_, name)(     \
      #name, __FILE__, __LINE__, &ITC_UT_CONCAT(unit_test_, name));                   \
  static void ITC_UT_CONCAT(unit_test_, name)()

// |a - b| <= tolerance (two NaNs match; a NaN against a number doesn't).
#define CHECK_NEAR(a, b, tolerance, what) \
  ::unit_tests::CheckNear(double(a), double(b), double(tolerance), (what), __FILE__, __LINE__)
// The same bits (floats as floats, doubles as doubles; integers as integers).
#define CHECK_EQ_BITS(a, b, what) ::unit_tests::CheckEqBits((a), (b), (what), __FILE__, __LINE__)
#define CHECK_EQ(a, b, what) \
  ::unit_tests::CheckEqU64(uint64_t(a), uint64_t(b), (what), __FILE__, __LINE__)
#define CHECK(condition, what) ::unit_tests::CheckTrue(bool(condition), (what), __FILE__, __LINE__)
