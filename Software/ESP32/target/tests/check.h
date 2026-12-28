// Smallest possible test helper: TEST(name) { CHECK(...); }  and one RUN_TESTS() per file.
#pragma once
#include <cmath>
#include <cstdio>
#include <vector>

struct TestCase { const char* name; void (*run)(); };
inline std::vector<TestCase>& test_cases() { static std::vector<TestCase> t; return t; }
inline int& failures() { static int n = 0; return n; }
struct TestEntry { TestEntry(const char* n, void (*f)()) { test_cases().push_back({n, f}); } };

#define TEST(name) static void name(); static TestEntry entry_##name(#name, name); static void name()
#define CHECK(ok) do { if ( !(ok) ) { failures()++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #ok); } } while (0)
#define CHECK_NEAR(a, b, tol) do { double a_ = (a), b_ = (b); if ( !(std::fabs(a_ - b_) <= (tol)) ) { failures()++; \
  printf("  FAIL %s:%d: %s = %.3f, expected %.3f\n", __FILE__, __LINE__, #a, a_, b_); } } while (0)
#define RUN_TESTS() int main() { for (auto& t : test_cases()) { int before = failures(); t.run(); \
  printf("%s %s\n", failures() == before ? "ok  " : "FAIL", t.name); } return failures() ? 1 : 0; }
