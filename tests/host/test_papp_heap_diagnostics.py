"""Test extracted production arena code using MSVC's vcvars64.bat environment."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]

STUBS = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <malloc.h>
#define PAPP_HEAP_ARENA_MB 4
#define PAPP_HEAP_ARENA_FIRST_MB 1
#define PAPP_MEM_LARGE 1
#define papp_log printf
#define __builtin_return_address(n) ((void *)0x1234)
static bool multiply_overflow(size_t a, size_t b, size_t *out)
{
    if (a && b > SIZE_MAX / a) return true;
    *out = a * b;
    return false;
}
#define __builtin_mul_overflow multiply_overflow
static void diagnostic_abort(void) { fflush(stdout); exit(42); }
#define abort diagnostic_abort
static void lock_take(void) {}
static void lock_give(void) {}
static void *papp_alloc(size_t n, int caps, size_t align)
{
    return _aligned_malloc(n, align ? align : 8);
}
static void papp_free(void *p) { _aligned_free(p); }
"""

CASES = r"""
int main(int argc, char **argv)
{
    unsigned char *initial = __wrap_realloc(NULL, 42);
    assert(initial);
    memset(initial, 0xAA, 42);
    __wrap_free(initial);
    unsigned char *p = __wrap_memalign(64, 37);
    assert(p && (uintptr_t)p % 64 == 0);
    memset(p, 0xAB, 37);
    if (argc > 1) {
        if (!strcmp(argv[1], "overrun")) p[37] = 0;
        else if (!strcmp(argv[1], "underrun")) p[-1] ^= 1;
        else if (!strcmp(argv[1], "foreign")) {
            int unrelated;
            __wrap_free(&unrelated);
            return 1;
        } else if (!strcmp(argv[1], "double")) {
            __wrap_free(p);
            __wrap_free(p);
            return 1;
        }
        __wrap_realloc(p, 100);
        return 1;
    }
    p = __wrap_realloc(p, 200000);
    assert(p);
    for (unsigned i = 0; i < 37; ++i) assert(p[i] == 0xAB);
    memset(p, 0xCD, 200000);
    p = __wrap_realloc(p, 21);
    assert(p);
    for (unsigned i = 0; i < 21; ++i) assert(p[i] == 0xCD);
    __wrap_free(p);
    p = __wrap_calloc(17, 19);
    assert(p);
    for (unsigned i = 0; i < 17 * 19; ++i) assert(p[i] == 0);
    __wrap_free(p);
    assert(!__wrap_calloc(SIZE_MAX, 2) && errno == ENOMEM);
#ifdef PAPP_HEAP_DIAGNOSTICS
    assert(!__wrap_malloc(SIZE_MAX) && errno == ENOMEM);
#endif
    p = __wrap_malloc(2 * 1024 * 1024);
    assert(p);
    memset(p, 0xEF, 2 * 1024 * 1024);
#ifdef PAPP_HEAP_DIAGNOSTICS
    assert(!__wrap_realloc(p, SIZE_MAX) && errno == ENOMEM);
#endif
    assert(p[0] == 0xEF && p[2 * 1024 * 1024 - 1] == 0xEF);
    __wrap_free(p);
    __wrap_free(NULL);
    assert(papp_heap_arena_used() == 0);
    return 0;
}
"""


class HeapDiagnosticsTest(unittest.TestCase):
    def test_valid_allocations_and_corruption_detection(self):
        compiler = shutil.which("cl")
        self.assertIsNotNone(compiler, "Run in the MSVC vcvars64.bat environment")
        source = (ROOT / "papp-sdk" / "runtime" / "libc_glue.c").read_text()
        first = source.index("#ifdef PAPP_HEAP_ARENA_MB")
        heap = source[first:source.index("void *_sbrk(", first)]
        with tempfile.TemporaryDirectory(prefix="papp-heap-") as temporary:
            directory = Path(temporary)
            harness = directory / "heap.c"
            harness.write_text(STUBS + heap + "#endif\n" + CASES)
            for enabled in (0, 1):
                executable = directory / f"heap-{enabled}.exe"
                flags = ["/DPAPP_HEAP_DIAGNOSTICS"] if enabled else []
                subprocess.run(
                    [compiler, "/nologo", "/std:c11", *flags,
                     "/I" + str(ROOT / "papp-sdk" / "runtime"),
                     str(harness), f"/Fe:{executable}"],
                    cwd=directory, check=True,
                )
                subprocess.run([str(executable)], check=True)
                if enabled:
                    for case, message in (
                        ("overrun", "write past requested size"),
                        ("underrun", "damaged header"),
                        ("foreign", "pointer outside heap pools"),
                        ("double", "invalid/double free"),
                    ):
                        with self.subTest(case=case):
                            result = subprocess.run(
                                [str(executable), case], capture_output=True, text=True,
                            )
                            self.assertEqual(result.returncode, 42, result.stdout + result.stderr)
                            self.assertIn(message, result.stdout)


if __name__ == "__main__":
    unittest.main()
