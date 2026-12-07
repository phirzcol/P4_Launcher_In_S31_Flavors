"""Run extracted production flip/handoff code with a simulated RGB completion ISR.

Windows: run with MSVC's vcvars64.bat environment, then python this file.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


def extract(path, start, end):
    source = path.read_text()
    first = source.index(start)
    return source[first:source.index(end, first)]


STUBS = r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
typedef int esp_err_t;
typedef void *esp_lcd_panel_handle_t;
typedef int esp_lcd_rgb_panel_event_data_t;
typedef int portMUX_TYPE;
typedef int BaseType_t;
typedef unsigned TickType_t;
typedef int *SemaphoreHandle_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_INVALID_ARG -2
#define ESP_ERR_INVALID_STATE -3
#define ESP_ERR_TIMEOUT -4
#define IRAM_ATTR
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(p) ((void)(p))
#define portEXIT_CRITICAL(p) ((void)(p))
#define portENTER_CRITICAL_ISR(p) ((void)(p))
#define portEXIT_CRITICAL_ISR(p) ((void)(p))
#define pdFALSE 0
#define pdTRUE 1
#define pdMS_TO_TICKS(ms) ((ms) / TEST_TICK_MS)
#define FLIP_WAIT_MS 100
#define ESP_LOGE(tag, ...) ((void)0)
static esp_lcd_panel_handle_t s_panel = (void *)1;
static uint16_t storage[2];
static uint16_t *s_fb[2] = { &storage[0], &storage[1] };
static int flip_sem, vsync_sem, wait_calls;
static bool complete_in_draw, complete_in_wait;
static esp_err_t draw_result;
struct lx_surface { int64_t next_present_us; };
typedef struct lx_surface lx_surface_t;
static int64_t clock_us;
static unsigned delay_calls;
static int64_t esp_timer_get_time(void) { return clock_us; }
static void vTaskDelay(TickType_t ticks)
{
    assert(ticks > 0);
    ++delay_calls;
    clock_us += (int64_t)ticks * TEST_TICK_MS * 1000;
}
typedef struct {
    struct { const void *buffer; unsigned pic_w, block_w, block_h;
             unsigned block_offset_x, block_offset_y; int srm_cm; } in;
    struct { void *buffer; size_t buffer_size; unsigned pic_w;
             unsigned block_offset_x, block_offset_y; int srm_cm; } out;
    int rotation_angle;
    float scale_x, scale_y;
} ppa_srm_oper_config_t;
#define PPA_SRM_ROTATION_ANGLE_0 0
#define PPA_SRM_COLOR_MODE_RGB565 0
#define ESP_CACHE_MSYNC_FLAG_DIR_C2M 1
#define ESP_CACHE_MSYNC_FLAG_DIR_M2C 2
static int s_srm, ppa_calls, cache_calls, cache_direction;
static esp_err_t ppa_result, cache_result;
static esp_err_t ppa_do_scale_rotate_mirror(int client, const ppa_srm_oper_config_t *op)
{
    (void)client; (void)op;
    ++ppa_calls;
    return ppa_result;
}
static esp_err_t esp_cache_msync(void *buffer, size_t size, int direction)
{
    (void)buffer; (void)size;
    ++cache_calls;
    cache_direction = direction;
    return cache_result;
}
static bool on_frame_complete(esp_lcd_panel_handle_t,
                             const esp_lcd_rgb_panel_event_data_t *, void *);
static int xSemaphoreTake(SemaphoreHandle_t sem, unsigned timeout)
{
    if (timeout) {
        ++wait_calls;
        if (complete_in_wait) on_frame_complete(NULL, NULL, NULL);
    }
    if (!*sem) return pdFALSE;
    --*sem;
    return pdTRUE;
}
static void xSemaphoreGiveFromISR(SemaphoreHandle_t sem, BaseType_t *woken)
{
    *sem = 1;
    *woken = pdTRUE;
}
static esp_err_t esp_lcd_panel_draw_bitmap(esp_lcd_panel_handle_t panel,
                                          int x, int y, int w, int h, void *pixels)
{
    (void)panel; (void)x; (void)y; (void)w; (void)h; (void)pixels;
    if (complete_in_draw) on_frame_complete(NULL, NULL, NULL);
    return draw_result;
}
"""

CASES = r"""
int main(void)
{
    s_flip = &flip_sem;
    s_vsync = &vsync_sem;
    on_vsync(NULL, NULL, NULL);
    assert(vsync_sem == 1);

    /* A stray event cannot release a future submission. */
    on_frame_complete(NULL, NULL, NULL);
    assert(flip_sem == 0);
    complete_in_draw = true;
    assert(bsp_display_show(1) == ESP_OK);
    assert(bsp_display_visible() == 0);
    assert(bsp_display_wait_flip(100));
    assert(bsp_display_visible() == 1);

    /* Timeout retains ownership; duplicate completion cannot leak a token. */
    complete_in_draw = false;
    assert(bsp_display_show(0) == ESP_OK);
    assert(!bsp_display_wait_flip(100));
    assert(bsp_display_show(1) == ESP_ERR_INVALID_STATE);
    assert(bsp_display_visible() == 1);
    on_frame_complete(NULL, NULL, NULL);
    on_frame_complete(NULL, NULL, NULL);
    assert(bsp_display_wait_flip(100));
    assert(bsp_display_visible() == 0 && flip_sem == 0);
    on_frame_complete(NULL, NULL, NULL);
    assert(flip_sem == 0);

    /* Failed submissions do not change the visible buffer or hold ownership. */
    draw_result = ESP_FAIL;
    assert(bsp_display_show(1) == ESP_FAIL);
    assert(bsp_display_wait_flip(100) && bsp_display_visible() == 0);
    draw_result = ESP_OK;
    complete_in_draw = true;
    assert(bsp_display_show(1) == ESP_OK && bsp_display_wait_flip(100));

    /* App and UI publication use the same helper. P4 must remain asynchronous. */
    complete_in_draw = false;
    complete_in_wait = true;
    int before = wait_calls;
    assert(show_frame(0) == ESP_OK);
#if CONFIG_IDF_TARGET_ESP32S31
    assert(wait_calls == before + 1 && bsp_display_visible() == 0);
#else
    assert(wait_calls == before && bsp_display_visible() == 1);
    assert(bsp_display_wait_flip(100));
#endif
    complete_in_wait = false;
    before = wait_calls;
#if CONFIG_IDF_TARGET_ESP32S31
    assert(show_frame(1) == ESP_ERR_TIMEOUT);
    assert(wait_calls == before + 1);
#else
    assert(show_frame(1) == ESP_OK && wait_calls == before);
#endif
    assert(bsp_display_show(0) == ESP_ERR_INVALID_STATE);
    on_frame_complete(NULL, NULL, NULL);
    assert(bsp_display_wait_flip(100));
    draw_result = ESP_FAIL;
    before = wait_calls;
    assert(show_frame(0) == ESP_FAIL && wait_calls == before);

    /* Unscaled presentation preserves offsets and pixels outside the viewport. */
    uint16_t src[] = {1, 2, 3, 4, 5, 6, 7, 8};
    uint16_t dst[24];
    for (unsigned i = 0; i < 24; ++i) dst[i] = 99;
    ppa_srm_oper_config_t op = {
        .in = {.buffer = src, .pic_w = 4, .block_w = 2, .block_h = 2,
               .block_offset_x = 1},
        .out = {.buffer = dst, .buffer_size = sizeof(dst), .pic_w = 6,
                .block_offset_x = 2, .block_offset_y = 1},
        .scale_x = 1.0f, .scale_y = 1.0f,
    };
    assert(transform_frame(&op) == ESP_OK);
#if CONFIG_IDF_TARGET_ESP32S31
    assert(ppa_calls == 0 && cache_calls == 1);
    assert(cache_direction == ESP_CACHE_MSYNC_FLAG_DIR_C2M);
    for (unsigned i = 0; i < 24; ++i) {
        uint16_t expected = i == 8 ? 2 : i == 9 ? 3 : i == 14 ? 6 : i == 15 ? 7 : 99;
        assert(dst[i] == expected);
    }
#else
    assert(ppa_calls == 1 && cache_calls == 0);
#endif
    uint16_t doubled[48];
    for (unsigned i = 0; i < 48; ++i) doubled[i] = 99;
    op.out.buffer = doubled;
    op.out.buffer_size = sizeof(doubled);
    op.out.pic_w = 8;
    op.scale_x = op.scale_y = 2.0f;
    before = ppa_calls;
    assert(transform_frame(&op) == ESP_OK);
#if CONFIG_IDF_TARGET_ESP32S31
    assert(ppa_calls == before && cache_direction == ESP_CACHE_MSYNC_FLAG_DIR_C2M);
    for (unsigned y = 0; y < 6; ++y)
        for (unsigned x = 0; x < 8; ++x) {
            uint16_t expected = 99;
            if (y >= 1 && y < 5 && x >= 2 && x < 6)
                expected = src[((y - 1) / 2) * 4 + 1 + (x - 2) / 2];
            assert(doubled[y * 8 + x] == expected);
        }
#else
    assert(ppa_calls == before + 1);
#endif
    op.scale_x = op.scale_y = 1.5f;
    before = cache_calls;
    assert(transform_frame(&op) == ESP_OK);
#if CONFIG_IDF_TARGET_ESP32S31
    assert(cache_calls == before + 1 && cache_direction == ESP_CACHE_MSYNC_FLAG_DIR_M2C);
#else
    assert(cache_calls == before);
#endif
    before = cache_calls;
    ppa_result = ESP_FAIL;
    assert(transform_frame(&op) == ESP_FAIL && cache_calls == before);
#if CONFIG_IDF_TARGET_ESP32S31
    ppa_result = ESP_OK;
    cache_result = ESP_FAIL;
    assert(transform_frame(&op) == ESP_FAIL);

    /* Cap actual transformation starts, including sub-tick waits and stalls. */
    lx_surface_t surface = {0};
    clock_us = 0;
    pace_surface(&surface);
    int64_t previous = clock_us;
    clock_us = 24999;
    pace_surface(&surface);
    assert(clock_us - previous >= 25000 &&
           clock_us - previous < 25000 + TEST_TICK_MS * 1000 && delay_calls > 0);
    previous = clock_us;
    for (unsigned i = 0; i < 100; ++i) {
        clock_us += 16000;
        pace_surface(&surface);
        assert(clock_us - previous >= 25000 &&
               clock_us - previous < 25000 + TEST_TICK_MS * 1000);
        previous = clock_us;
    }
    clock_us += 2000000;
    unsigned before_delay = delay_calls;
    pace_surface(&surface);
    assert(delay_calls == before_delay);
    previous = clock_us;
    pace_surface(&surface);
    assert(clock_us - previous >= 25000 &&
           clock_us - previous < 25000 + TEST_TICK_MS * 1000);
#endif
    return 0;
}
"""


class PresentTest(unittest.TestCase):
    def test_flip_ownership_and_target_specific_handoff(self):
        compiler = shutil.which("cl")
        self.assertIsNotNone(compiler, "Run in the MSVC vcvars64.bat environment")
        board = ROOT / "boards" / "waveshare_s31_43" / "board" / "board_display.c"
        compositor = ROOT / "components" / "lx_comp" / "lx_comp.c"
        code = STUBS
        code += extract(board, "static SemaphoreHandle_t s_vsync", "esp_err_t bsp_display_init(")
        code += extract(board, "int bsp_display_fb_count(", "bool bsp_display_wait_vsync(")
        code += extract(compositor, "#if CONFIG_IDF_TARGET_ESP32S31\nstatic void pace_surface(",
                        "esp_err_t lx_comp_init(")
        code += CASES
        with tempfile.TemporaryDirectory(prefix="s31-present-") as temporary:
            directory = Path(temporary)
            source = directory / "present.c"
            source.write_text(code)
            for target, tick_ms in ((0, 1), (1, 1), (1, 10)):
                with self.subTest(s31=target, tick_ms=tick_ms):
                    executable = directory / f"present-{target}-{tick_ms}.exe"
                    subprocess.run(
                        [compiler, "/nologo", "/std:c11", f"/DCONFIG_IDF_TARGET_ESP32S31={target}",
                         f"/DTEST_TICK_MS={tick_ms}",
                         str(source), f"/Fe:{executable}"],
                        cwd=directory, check=True,
                    )
                    subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    unittest.main()
