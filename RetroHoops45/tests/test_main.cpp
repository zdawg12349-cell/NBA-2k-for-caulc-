// RetroHoops45 - host test runner: ./rh45_tests [suite-filter]
#include "testfw.h"
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "../src/platform/nspire_platform.h"

namespace testfw {
struct Entry { const char* suite; const char* name; TestFn fn; };
static Entry s_tests[512];
static int s_n = 0;
static int s_failsThis = 0;
int g_checks = 0;
Reg::Reg(const char* suite, const char* name, TestFn fn) {
    if (s_n < 512) { s_tests[s_n].suite = suite; s_tests[s_n].name = name; s_tests[s_n].fn = fn; ++s_n; }
}
void fail(const char* file, int line, const char* expr) {
    if (s_failsThis < 8) printf("    FAIL %s:%d: %s\n", file, line, expr);
    ++s_failsThis;
}
void note(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    printf("    note: "); vprintf(fmt, ap); printf("\n");
    va_end(ap);
}
} // namespace testfw

int main(int argc, char** argv) {
    using namespace testfw;
    const char* filter = argc > 1 ? argv[1] : 0;
    // save-file tests write into a scratch folder, never into the project
    mkdir("build", 0755);
    mkdir("build/host", 0755);
    mkdir("build/host/testdata", 0755);
    setenv("RH_DATA_DIR", "build/host/testdata", 1);
    platform::init(argc, argv);
    int run = 0, failed = 0;
    for (int i = 0; i < s_n; ++i) {
        if (filter && !strstr(s_tests[i].suite, filter) && !strstr(s_tests[i].name, filter)) continue;
        s_failsThis = 0;
        clock_t t0 = clock();
        s_tests[i].fn();
        double ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
        ++run;
        if (s_failsThis) { ++failed; printf("[FAIL] %s.%s (%d failures, %.0f ms)\n", s_tests[i].suite, s_tests[i].name, s_failsThis, ms); }
        else printf("[ ok ] %s.%s (%.0f ms)\n", s_tests[i].suite, s_tests[i].name, ms);
    }
    printf("\n%d tests, %d checks, %d failed\n", run, g_checks, failed);
    return failed ? 1 : 0;
}
