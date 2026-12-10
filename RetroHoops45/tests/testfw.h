// RetroHoops45 - minimal host test framework (no external dependencies)
#pragma once
#include <stdio.h>

namespace testfw {
typedef void (*TestFn)();
struct Reg { Reg(const char* suite, const char* name, TestFn fn); };
void fail(const char* file, int line, const char* expr);
void note(const char* fmt, ...);
extern int g_checks;
} // namespace testfw

#define TEST(suite, name) \
    static void suite##_##name(); \
    static testfw::Reg suite##_##name##_reg(#suite, #name, suite##_##name); \
    static void suite##_##name()

#define CHECK(expr) do { ++testfw::g_checks; if (!(expr)) testfw::fail(__FILE__, __LINE__, #expr); } while (0)
#define CHECK_MSG(expr, ...) do { ++testfw::g_checks; if (!(expr)) { testfw::note(__VA_ARGS__); testfw::fail(__FILE__, __LINE__, #expr); } } while (0)
