"""Test NetSurf's production scheduler under allocation failure with MSVC."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]

STUBS = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
typedef int nserror;
#define NSERROR_OK 0
#define NSERROR_NOMEM 1
#define ERROR 2
#define DEBUG 3
#define NSLOG(cat, level, ...) do { if (level == ERROR) ++logged_errors; } while (0)
struct timeval { long tv_sec, tv_usec; };
static bool fail_allocation;
static int logged_errors, time_reads, callbacks;
static long now_ms;
static void *test_calloc(size_t n, size_t size)
{
    return fail_allocation ? NULL : calloc(n, size);
}
#define calloc test_calloc
static int gettimeofday(struct timeval *tv, void *tz)
{
    assert(tv != NULL);
    ++time_reads;
    tv->tv_sec = now_ms / 1000;
    tv->tv_usec = now_ms % 1000 * 1000;
    return 0;
}
#define timeradd(a,b,out) do { \
    (out)->tv_sec = (a)->tv_sec + (b)->tv_sec; \
    (out)->tv_usec = (a)->tv_usec + (b)->tv_usec; \
    if ((out)->tv_usec >= 1000000) { ++(out)->tv_sec; (out)->tv_usec -= 1000000; } \
} while (0)
#define timersub(a,b,out) do { \
    (out)->tv_sec = (a)->tv_sec - (b)->tv_sec; \
    (out)->tv_usec = (a)->tv_usec - (b)->tv_usec; \
    if ((out)->tv_usec < 0) { --(out)->tv_sec; (out)->tv_usec += 1000000; } \
} while (0)
#define timercmp(a,b,op) (((a)->tv_sec == (b)->tv_sec) ? \
    (a)->tv_usec op (b)->tv_usec : (a)->tv_sec op (b)->tv_sec)
"""

CASES = r"""
static void callback(void *p) { callbacks += *(int *)p; }
int main(void)
{
    int first = 1, second = 10;
    assert(framebuffer_schedule(50, callback, &first) == NSERROR_OK);
    int previous_reads = time_reads;
    fail_allocation = true;
    assert(framebuffer_schedule(0, callback, &second) == NSERROR_NOMEM);
    assert(logged_errors == 1 && time_reads == previous_reads);
    now_ms = 51;
    assert(schedule_run() == -1 && callbacks == 1);
    fail_allocation = false;
    assert(framebuffer_schedule(0, callback, &second) == NSERROR_OK);
    ++now_ms;
    assert(schedule_run() == -1 && callbacks == 11);
    return 0;
}
"""


class ScheduleTest(unittest.TestCase):
    def test_allocation_failure_is_reported_without_losing_other_callbacks(self):
        compiler = shutil.which("cl")
        self.assertIsNotNone(compiler, "Run in the MSVC vcvars64.bat environment")
        path = ROOT / "apps" / "netsurf" / "src" / "netsurf" / "frontends" / "framebuffer" / "schedule.c"
        text = path.read_text()
        first = text.index("static struct nscallback *schedule_list")
        code = STUBS + text[first:text.index("void list_schedule(", first)] + CASES
        with tempfile.TemporaryDirectory(prefix="netsurf-schedule-") as temporary:
            directory = Path(temporary)
            source = directory / "schedule.c"
            executable = directory / "schedule.exe"
            source.write_text(code)
            subprocess.run(
                [compiler, "/nologo", "/std:c11", str(source), f"/Fe:{executable}"],
                cwd=directory, check=True,
            )
            subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    unittest.main()
