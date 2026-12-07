/* S31 QMI8658 pointer and the shared BOOT button. */
#include "lx_input.h"
#include "lx_input_priv.h"
#include "lx_tilt_button.h"
#include "bsp.h"
#include <math.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

static const char *TAG = "lx_tilt";
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static uint8_t s_sensitivity = 50, s_axes;
static bool s_recenter = true;

void lx_input_tilt_settings(uint8_t *sensitivity, uint8_t *axes)
{
    taskENTER_CRITICAL(&s_lock);
    if (sensitivity) *sensitivity = s_sensitivity;
    if (axes) *axes = s_axes;
    taskEXIT_CRITICAL(&s_lock);
}

esp_err_t lx_input_tilt_set(uint8_t sensitivity, uint8_t axes)
{
    if (sensitivity < 10 || sensitivity > 100 || axes > 7) return ESP_ERR_INVALID_ARG;
    nvs_handle_t h;
    esp_err_t err = nvs_open("p4tilt", NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_u8(h, "sens", sensitivity);
    if (err == ESP_OK) err = nvs_set_u8(h, "axes", axes);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) return err;
    taskENTER_CRITICAL(&s_lock);
    s_sensitivity = sensitivity;
    s_axes = axes;
    s_recenter = true;
    taskEXIT_CRITICAL(&s_lock);
    return ESP_OK;
}

void lx_input_tilt_recenter(void)
{
    taskENTER_CRITICAL(&s_lock);
    s_recenter = true;
    taskEXIT_CRITICAL(&s_lock);
}

static void tilt_task(void *arg)
{
    (void)arg;
    bool attached = false, ready = false, warned = false;
    lx_tilt_button_t button = { .wait_release = true };
    int64_t retry_at = 0;
    float zero_x = 0, zero_y = 0, smooth_x = 0, smooth_y = 0, rem_x = 0, rem_y = 0;
    for (;;) {
        int64_t now = esp_timer_get_time();
        bool raw_now = (bsp_buttons_read() & BSP_BTN_HOME) != 0;
        unsigned events = lx_tilt_button_update(&button, raw_now, attached, now);
        if (events & LX_TILT_HOME_DOWN) lx_input_board_update(BSP_BTN_HOME);
        if (events & LX_TILT_HOME_UP) lx_input_board_update(0);
        if ((events & LX_TILT_DRAG_CHANGE) && attached)
            lx_input_mouse_report(LX_MOUSE_TILT, 0, 0, 0, 0, button.dragging ? PAPP_MOUSE_LEFT : 0);
        if ((events & LX_TILT_CLICK) && attached) {
            lx_input_mouse_report(LX_MOUSE_TILT, 0, 0, 0, 0, PAPP_MOUSE_LEFT);
            lx_input_mouse_report(LX_MOUSE_TILT, 0, 0, 0, 0, 0);
        }

        bool external = lx_input_tilt_has_external();
        if (external && attached) {
            lx_input_mouse_detach(LX_MOUSE_TILT);
            attached = ready = false;
        }
        if (!external && now >= retry_at) {
            int x = bsp_analog_read(BSP_ANALOG_ACCEL_X);
            int y = bsp_analog_read(BSP_ANALOG_ACCEL_Y);
            if (x < 0 || y < 0) {
                if (!warned) ESP_LOGW(TAG, "accelerometer unavailable; retrying");
                warned = true;
                retry_at = now + 500000;
                if (attached) lx_input_mouse_detach(LX_MOUSE_TILT);
                attached = ready = false;
            } else {
                if (warned) ESP_LOGI(TAG, "accelerometer recovered");
                warned = false;
                float gx = (x - 32768) / 4096.0f, gy = (y - 32768) / 4096.0f;
                taskENTER_CRITICAL(&s_lock);
                uint8_t sensitivity = s_sensitivity, axes = s_axes;
                bool center = s_recenter;
                s_recenter = false;
                taskEXIT_CRITICAL(&s_lock);
                if (!ready || center) {
                    zero_x = gx; zero_y = gy; smooth_x = smooth_y = rem_x = rem_y = 0;
                    ready = true;
                }
                smooth_x += (gx - zero_x - smooth_x) * 0.2f;
                smooth_y += (gy - zero_y - smooth_y) * 0.2f;
                float cx = (axes & 4) ? smooth_y : smooth_x;
                float cy = (axes & 4) ? smooth_x : smooth_y;
                if (axes & 1) cx = -cx;
                if (axes & 2) cy = -cy;
                if (!attached) { lx_input_mouse_attach(LX_MOUSE_TILT); attached = true; }
                if (fabsf(cx) > 0.04f) rem_x += cx * 12.0f * sensitivity / 50.0f;
                if (fabsf(cy) > 0.04f) rem_y += cy * 12.0f * sensitivity / 50.0f;
                int dx = (int)rem_x, dy = (int)rem_y;
                rem_x -= dx; rem_y -= dy;
                if (dx || dy) lx_input_mouse_report(LX_MOUSE_TILT, dx, dy, 0, 0,
                                                     button.dragging ? PAPP_MOUSE_LEFT : 0);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

esp_err_t lx_input_tilt_start(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open("p4tilt", NVS_READONLY, &h);
    const char *sens_key = "sens", *axes_key = "axes";
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        err = nvs_open("settings", NVS_READONLY, &h);
        sens_key = "tilt_sens";
        axes_key = "tilt_axes";
    }
    if (err == ESP_OK) {
        uint8_t v;
        err = nvs_get_u8(h, sens_key, &v);
        if (err == ESP_OK && v >= 10 && v <= 100) s_sensitivity = v;
        else if (err != ESP_ERR_NVS_NOT_FOUND) ESP_LOGW(TAG, "invalid saved sensitivity");
        err = nvs_get_u8(h, axes_key, &v);
        if (err == ESP_OK && v <= 7) s_axes = v;
        else if (err != ESP_ERR_NVS_NOT_FOUND) ESP_LOGW(TAG, "invalid saved axes");
        nvs_close(h);
    } else if (err != ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGW(TAG, "tilt settings: %s", esp_err_to_name(err));
    }
    return xTaskCreatePinnedToCore(tilt_task, "lx_tilt", 4096, NULL, 6, NULL, 0) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
