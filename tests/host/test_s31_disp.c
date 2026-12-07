/* MSVC: force-include this file when compiling lx_svc_disp.c. */
#ifdef _MSC_VER
#define __attribute__(x)
#define __ATOMIC_SEQ_CST 0
#define __atomic_add_fetch(p, n, order) (*(p) += (n))
#define __atomic_sub_fetch(p, n, order) (*(p) -= (n))
#endif
#define CONFIG_IDF_TARGET_ESP32S31 1
#include "lx_comp.h"
#include "lx_input.h"
#include "papp_abi.h"
#include <assert.h>

struct lx_surface { int unused; };
static lx_surface_t surface, invalid;
static int touch_result = -1;
static bool ui, native, connected, pressed, outside;
static int pointer_calls;
volatile uint32_t lx_svc_busy_count;
volatile bool lx_svc_exit_flag;
extern const papp_if_disp_t lx_if_disp;

bool lx_ui_owns_touch(void) { return ui; }
void lx_overlay_poll(void) {}
void lx_comp_display_size(int *w, int *h) { *w = 800; *h = 480; }
lx_surface_t *lx_comp_surface_create(int w, int h, lx_scale_t s, int n) { (void)w; (void)h; (void)s; (void)n; return &surface; }
void lx_comp_surface_destroy(lx_surface_t *s) { (void)s; }
uint16_t *lx_comp_lock(lx_surface_t *s, int *stride) { (void)s; (void)stride; return 0; }
esp_err_t lx_comp_present(lx_surface_t *s) { (void)s; return ESP_OK; }
esp_err_t lx_comp_present_ext(lx_surface_t *s, const void *p) { (void)s; (void)p; return ESP_OK; }
esp_err_t lx_comp_blit(lx_surface_t *s, const lx_blit_t *b) { (void)s; (void)b; return ESP_OK; }
esp_err_t lx_comp_fill(lx_surface_t *s, int x, int y, int w, int h, uint16_t c)
{ (void)s; (void)x; (void)y; (void)w; (void)h; (void)c; return ESP_OK; }
esp_err_t lx_comp_blit_yuv(lx_surface_t *s, const lx_yuv_t *y) { (void)s; (void)y; return ESP_OK; }
bool lx_comp_surface_valid(const lx_surface_t *s) { return s == &surface; }
bool lx_comp_touch_map(lx_surface_t *s, bsp_touch_point_t *p)
{
    assert(s == &surface);
    if (outside) return false;
    p->x /= 2; p->y /= 2;
    return true;
}
int lx_comp_touch_read(lx_surface_t *s, bsp_touch_point_t *p, int max)
{
    (void)max;
    if (s != &surface) return -1;
    if (touch_result > 0) p[0] = (bsp_touch_point_t){ .x = 11, .y = 12 };
    return touch_result;
}
int bsp_touch_read(bsp_touch_point_t *p, int max)
{
    (void)max;
    if (touch_result > 0) p[0] = (bsp_touch_point_t){ .x = 21, .y = 22 };
    return touch_result;
}
bool lx_input_pointer_app_touch(void) { return !native; }
bool lx_input_pointer(int *x, int *y, bool *down, bool consume)
{
    assert(lx_svc_busy_count == 1 && consume);
    pointer_calls++;
    *x = 400; *y = 200; *down = pressed;
    return connected;
}

int main(void)
{
    papp_touch_point_t p = {0};
    papp_surface_t *s = (papp_surface_t *)&surface;
    connected = pressed = true;
    assert(lx_if_disp.touch_read(s, &p, 1) == 1 && p.x == 200 && p.y == 100);
    pressed = false;
    assert(lx_if_disp.touch_read(s, &p, 1) == 0);
    connected = false;
    assert(lx_if_disp.touch_read(s, &p, 1) == -1);
    connected = pressed = true;
    outside = true;
    assert(lx_if_disp.touch_read(s, &p, 1) == 0);
    outside = false;
    touch_result = 1;
    assert(lx_if_disp.touch_read(s, &p, 1) == 1 && p.x == 11 && p.y == 12);
    touch_result = -1;
    native = true;
    assert(lx_if_disp.touch_read(s, &p, 1) == -1);
    native = false;
    ui = true;
    int calls = pointer_calls;
    assert(lx_if_disp.touch_read(s, &p, 1) == 0 && pointer_calls == calls);
    ui = false;
    assert(lx_if_disp.touch_read((papp_surface_t *)&invalid, &p, 1) == -1 && pointer_calls == calls);
    assert(lx_if_disp.touch_read(NULL, &p, 1) == 1 && p.x == 400 && p.y == 200);
    assert(lx_svc_busy_count == 0);
    return 0;
}
