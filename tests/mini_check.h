// TEST_CASE and CHECK for a check's C++ fixture: each case run in turn, a failed CHECK said with its case and line, the
// exit code 1 when any failed. No framework, no dependency.
#pragma once
#include <cstdio>
#include <vector>

namespace mini_check {
struct Case { const char* name; void (*run)(); };
inline std::vector<Case>& cases() { static std::vector<Case> all; return all; }
inline const char* running = "";
inline int failed = 0;
struct Add { Add(const char* name, void (*run)()) { cases().push_back({name, run}); } };
inline int run_all() {
    for (const Case& c : cases()) running = c.name, c.run();
    std::printf("%zu cases, %d checks failed\n", cases().size(), failed);
    return failed ? 1 : 0;
}
}   // namespace mini_check
#define MINI_CAT2(a, b) a##b
#define MINI_CAT(a, b) MINI_CAT2(a, b)
#define TEST_CASE(name) \
    static void MINI_CAT(case_, __LINE__)(); \
    static const mini_check::Add MINI_CAT(add_, __LINE__){name, MINI_CAT(case_, __LINE__)}; \
    static void MINI_CAT(case_, __LINE__)()
#define CHECK(cond) \
    do { if (!(cond)) mini_check::failed++, std::printf("FAIL [%s] line %d: %s\n", mini_check::running, __LINE__, #cond); } while (0)
