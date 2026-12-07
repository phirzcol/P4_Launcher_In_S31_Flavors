"""Exercise the production status and widget setters under allocation failure."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "apps" / "netsurf" / "src" / "netsurf"

COMMON = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
static bool fail_allocation;
static int errors;
#define ERROR 1
#define NSLOG(cat, level, ...) (++errors)
static char *test_strdup(const char *text)
{
    if (fail_allocation) return NULL;
    size_t size = strlen(text) + 1;
    char *copy = malloc(size);
    assert(copy != NULL);
    memcpy(copy, text, size);
    return copy;
}
#define strdup test_strdup
"""

STATUS = r"""
struct browser_window {
    struct browser_window *parent;
    struct { char *text; int text_len, match, miss; } status;
    void *window;
};
static int updates;
static void set_status(void *window, const char *text)
{
    assert(text != NULL);
    ++updates;
}
struct window_table { void (*set_status)(void *, const char *); };
static struct window_table window_table = { set_status };
struct gui_table { struct window_table *window; };
static struct gui_table gui_table = { &window_table };
static struct gui_table *guit = &gui_table;
"""

STATUS_CASES = r"""
int main(void)
{
    struct browser_window bw = {0};
    fail_allocation = true;
    browser_window_set_status(&bw, "initial");
    assert(errors == 1 && updates == 0 && bw.status.text == NULL);
    fail_allocation = false;
    browser_window_set_status(&bw, "short");
    char *saved = bw.status.text;
    fail_allocation = true;
    browser_window_set_status(&bw, "longer error message");
    assert(errors == 2 && updates == 1);
    assert(bw.status.text == saved && bw.status.text_len == 5);
    assert(strcmp(saved, "short") == 0);
    browser_window_set_status(&bw, "tiny");
    assert(updates == 2 && strcmp(saved, "tiny") == 0);
    fail_allocation = false;
    browser_window_set_status(&bw, "longer error message");
    assert(updates == 3 && strcmp(bw.status.text, "longer error message") == 0);
    free(bw.status.text);
    return 0;
}
"""

WIDGET = r"""
#define NETSURF_PAPP 1
#define FB_WIDGET_TYPE_TEXT 1
typedef int plot_font_style_t;
typedef struct {
    int type, height;
    union { struct {
        char *text;
        int len, idx, width, idx_offset;
        bool all;
    } text; } u;
} fbtk_widget_t;
static int redraws;
static void fb_text_font_style(fbtk_widget_t *w, int *fh, int *border,
                              plot_font_style_t *style)
{ *fh = 10; *border = 1; *style = 0; }
static void fb_font_width(plot_font_style_t *style, const char *text,
                          int length, int *width)
{ assert(text != NULL); *width = length; }
static bool fbtk_get_caret(fbtk_widget_t *w, int *x, int *y, int *h)
{ return false; }
static void fb_text_input_remove_caret_cb(void) {}
static void fbtk_set_caret(fbtk_widget_t *w, bool active, int x, int y,
                           int h, void (*callback)(void)) {}
static void fbtk_request_redraw(fbtk_widget_t *w) { ++redraws; }
"""

WIDGET_CASES = r"""
int main(void)
{
    fbtk_widget_t widget = {0};
    widget.type = FB_WIDGET_TYPE_TEXT;
    fail_allocation = true;
    fbtk_set_text(&widget, "initial");
    assert(errors == 1 && redraws == 0 && widget.u.text.text == NULL);
    fail_allocation = false;
    fbtk_set_text(&widget, "short");
    char *saved = widget.u.text.text;
    fail_allocation = true;
    fbtk_set_text(&widget, "longer error message");
    assert(errors == 2 && redraws == 1);
    assert(widget.u.text.text == saved && widget.u.text.len == 5);
    assert(strcmp(saved, "short") == 0);
    fbtk_set_text(&widget, saved);
    assert(errors == 2 && redraws == 1);
    fail_allocation = false;
    fbtk_set_text(&widget, "longer error message");
    assert(redraws == 2 && strcmp(widget.u.text.text, "longer error message") == 0);
    fbtk_set_text(&widget, widget.u.text.text);
    assert(redraws == 2);
    free(widget.u.text.text);
    return 0;
}
"""


class TextOOMTest(unittest.TestCase):
    def run_harness(self, path, start, end, stubs, cases):
        compiler = shutil.which("cl")
        self.assertIsNotNone(compiler, "Run in the MSVC vcvars64.bat environment")
        text = path.read_text()
        first = text.index(start)
        code = COMMON + stubs + text[first:text.index(end, first)] + cases
        with tempfile.TemporaryDirectory(prefix="netsurf-text-") as temporary:
            directory = Path(temporary)
            source = directory / "text.c"
            executable = directory / "text.exe"
            source.write_text(code)
            subprocess.run(
                [compiler, "/nologo", "/std:c11", str(source), f"/Fe:{executable}"],
                cwd=directory, check=True,
            )
            subprocess.run([str(executable)], check=True)

    def test_status_failure_preserves_cache_and_allows_recovery(self):
        self.run_harness(
            SOURCE / "desktop" / "browser_window.c",
            "void browser_window_set_status(", "/* Exported interface",
            STATUS, STATUS_CASES,
        )

    def test_widget_failure_preserves_text_and_allows_recovery(self):
        self.run_harness(
            SOURCE / "frontends" / "framebuffer" / "fbtk" / "text.c",
            "void\nfbtk_set_text(", "/* exported function",
            WIDGET, WIDGET_CASES,
        )


if __name__ == "__main__":
    unittest.main()
