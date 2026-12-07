"""Test production CSS cleanup ownership during failed style selection."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]

STUBS = r"""
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define CSS_PSEUDO_ELEMENT_COUNT 5
#define CSS_ORIGIN_AUTHOR 3
static void *borrowed_bloom;
static unsigned freed;
static void test_free(void *p)
{
    assert(p != borrowed_bloom);
    if (p) ++freed;
    free(p);
}
#define free test_free
struct css_node_data {
    void *bloom;
    struct { void *styles[CSS_PSEUDO_ELEMENT_COUNT]; } partial;
};
typedef struct {
    void *results;
    struct css_node_data *node_data;
    void **classes;
    uint32_t n_classes;
    void *id;
    struct { void *ns, *name; } element;
    struct { void *style[CSS_PSEUDO_ELEMENT_COUNT]; } *revert;
} css_select_state;
static void css_select_results_destroy(void *p) { free(p); }
static void css_computed_style_destroy(void *p) { free(p); }
static void lwc_string_unref(void *p) { free(p); }
"""

CASES = r"""
int main(void)
{
    int root_bloom[8] = {0};
    for (unsigned heap_parent = 0; heap_parent < 2; ++heap_parent) {
        borrowed_bloom = heap_parent ? calloc(8, sizeof(int)) : root_bloom;
        css_select_state state = {0};
        state.results = calloc(1, 4);
        state.node_data = calloc(1, sizeof(*state.node_data));
        state.node_data->bloom = borrowed_bloom;
        unsigned before = freed;
        css_select__finalise_selection_state(&state);
        assert(freed == before + 2);
        if (heap_parent) {
            void *parent = borrowed_bloom;
            borrowed_bloom = NULL;
            free(parent);
        }
    }
    borrowed_bloom = NULL;
    struct css_node_data *published = calloc(1, sizeof(*published));
    published->bloom = calloc(8, sizeof(int));
    css_select_state transferred = {0};
    unsigned before = freed;
    css_select__finalise_selection_state(&transferred);
    assert(freed == before);
    css__destroy_node_data(published);
    assert(freed == before + 2);
    return 0;
}
"""


class CleanupTest(unittest.TestCase):
    def test_blank_style_composition_failure_frees_only_valid_outputs(self):
        compiler = shutil.which("cl")
        self.assertIsNotNone(compiler, "Run in the MSVC vcvars64.bat environment")
        path = ROOT / "apps" / "netsurf" / "src" / "netsurf" / "content" / "handlers" / "css" / "select.c"
        text = path.read_text()
        first = text.index("css_computed_style *nscss_get_blank_style(")
        function = text[first:text.index("/*****", first)]
        stubs = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
typedef int css_error;
typedef int css_unit_ctx;
typedef int css_computed_style;
typedef struct { void *ctx; } nscss_select_ctx;
#define CSS_OK 0
#define CSS_NOMEM 1
static int selection_handler, mode, destroyed;
static css_computed_style *partial, *composed;
static bool partial_live, composed_live;
static css_error css_select_default_style(void *ctx, void *handler, void *pw,
                                         css_computed_style **result)
{
    partial = malloc(sizeof(*partial));
    assert(partial);
    partial_live = true;
    *result = partial;
    return CSS_OK;
}
static css_error css_computed_style_compose(const css_computed_style *parent,
    const css_computed_style *child, const css_unit_ctx *units, css_computed_style **result)
{
    if (mode == 0) return CSS_NOMEM;
    composed = malloc(sizeof(*composed));
    assert(composed);
    composed_live = true;
    *result = composed;
    return mode == 2 ? CSS_NOMEM : CSS_OK;
}
static css_error css_computed_style_destroy(css_computed_style *style)
{
    if (!style) return CSS_OK;
    if (style == partial && partial_live) partial_live = false;
    else { assert(style == composed && composed_live); composed_live = false; }
    ++destroyed;
    free(style);
    return CSS_OK;
}
"""
        cases = r"""
int main(void)
{
    nscss_select_ctx ctx = {0};
    mode = 1;
    css_computed_style *result = nscss_get_blank_style(&ctx, NULL, NULL);
    assert(result && destroyed == 1);
    css_computed_style_destroy(result);
    mode = 0;
    assert(nscss_get_blank_style(&ctx, NULL, NULL) == NULL && destroyed == 3);
    mode = 2;
    assert(nscss_get_blank_style(&ctx, NULL, NULL) == NULL && destroyed == 5);
    return 0;
}
"""
        with tempfile.TemporaryDirectory(prefix="netsurf-blank-style-") as temporary:
            directory = Path(temporary)
            source = directory / "style.c"
            executable = directory / "style.exe"
            source.write_text(stubs + function + cases)
            subprocess.run(
                [compiler, "/nologo", "/std:c11", str(source), f"/Fe:{executable}"],
                cwd=directory, check=True,
            )
            subprocess.run([str(executable)], check=True)

    def test_failed_selection_preserves_borrowed_blooms_and_published_ownership(self):
        compiler = shutil.which("cl")
        self.assertIsNotNone(compiler, "Run in the MSVC vcvars64.bat environment")
        path = ROOT / "apps" / "netsurf" / "src" / "libcss" / "src" / "select" / "select.c"
        text = path.read_text()
        first = text.index("static void css__destroy_node_data(")
        destroy = text[first:text.index("/* Exported function", first)]
        first = text.index("static void css_select__finalise_selection_state(")
        finalise = text[first:text.index("/**", first)]
        with tempfile.TemporaryDirectory(prefix="netsurf-css-") as temporary:
            directory = Path(temporary)
            source = directory / "cleanup.c"
            executable = directory / "cleanup.exe"
            source.write_text(STUBS + destroy + finalise + CASES)
            subprocess.run(
                [compiler, "/nologo", "/std:c11", str(source), f"/Fe:{executable}"],
                cwd=directory, check=True,
            )
            subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    unittest.main()
