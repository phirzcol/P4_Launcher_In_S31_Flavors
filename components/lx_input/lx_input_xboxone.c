/*
 * PDP Xbox One transport adapted from the S31 launcher, Copyright (c) 2026 Gil Tal.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
#include "lx_input.h"
#include "lx_xboxone_report.h"
#include <string.h>
#include "esp_log.h"
#include "usb/usb_host.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "lx_xboxone";
static usb_host_client_handle_t s_client;
static uint8_t s_new[8];
static unsigned s_nnew;
static const uint8_t startup[][7] = {
    {0x05, 0x20, 1, 1, 0}, {0x0a, 0x20, 2, 3, 0, 1, 20},
    {0x06, 0x20, 3, 2, 1, 0}, {0x06, 0x20, 4, 2, 2, 0},
};
static const uint8_t startup_len[] = {5, 7, 6, 6};

typedef struct {
    usb_device_handle_t dev;
    usb_transfer_t *in, *out;
    uint8_t address, iface, in_ep, out_ep;
    int player;
    bool claimed, gone, closing, out_busy;
    unsigned pending, head, tail;
    uint8_t commands[8][16], lengths[8];
    lx_xboxone_state_t state;
} pad_t;
static pad_t s_pad;

static bool queue_command(pad_t *p, const uint8_t *data, size_t len)
{
    if (p->head - p->tail == 8 || len > sizeof(p->commands[0])) {
        ESP_LOGE(TAG, "controller command queue overflow");
        p->gone = true;
        return false;
    }
    unsigned slot = p->head++ % 8;
    memcpy(p->commands[slot], data, len);
    p->lengths[slot] = (uint8_t)len;
    return true;
}

static void in_done(usb_transfer_t *t)
{
    pad_t *p = t->context;
    --p->pending;
    if (p->gone) return;
    if (t->status != USB_TRANSFER_STATUS_COMPLETED) {
        ESP_LOGW(TAG, "controller input transfer failed: %d", t->status);
        p->gone = true;
        return;
    }
    const uint8_t *r = t->data_buffer;
    size_t n = t->actual_num_bytes;
    if (lx_xboxone_decode(&p->state, r, n)) {
        if (n >= 6 && r[0] == 0x07 && (r[1] & 0x10)) {
            const uint8_t ack[] = {0x01, 0x20, r[2], 9, 0, 0x07, 0x20, 2, 0, 0, 0, 0, 0};
            if (!queue_command(p, ack, sizeof(ack))) return;
        }
        lx_xboxone_state_t *s = &p->state;
        lx_input_pad_update(p->player, s->buttons | (s->guide ? PAPP_BTN_HOME : 0),
                            s->lx, s->ly, s->rx, s->ry, s->lt, s->rt);
    }
    esp_err_t err = usb_host_transfer_submit(t);
    if (err == ESP_OK) ++p->pending;
    else {
        ESP_LOGE(TAG, "controller input resubmit: %s", esp_err_to_name(err));
        p->gone = true;
    }
}

static void out_done(usb_transfer_t *t)
{
    pad_t *p = t->context;
    --p->pending;
    p->out_busy = false;
    ++p->tail;
    if (!p->gone && t->status != USB_TRANSFER_STATUS_COMPLETED) {
        ESP_LOGE(TAG, "controller output failed: %d", t->status);
        p->gone = true;
    }
}

static bool find_interface(const usb_config_desc_t *cfg, uint8_t *iface, uint8_t *in,
                           uint8_t *out, uint16_t *mps)
{
    const uint8_t *d = (const uint8_t *)cfg, *end = d + cfg->wTotalLength;
    bool matching = false;
    for (; d + 2 <= end && d[0] >= 2 && d + d[0] <= end; d += d[0]) {
        if (d[1] == USB_B_DESCRIPTOR_TYPE_INTERFACE) {
            if (matching && *in && *out) break;
            if (d[0] < sizeof(usb_intf_desc_t)) return false;
            const usb_intf_desc_t *i = (const usb_intf_desc_t *)d;
            matching = i->bAlternateSetting == 0 && i->bInterfaceClass == 0xff &&
                       i->bInterfaceSubClass == 0x47 && i->bInterfaceProtocol == 0xd0;
            if (matching) { *iface = i->bInterfaceNumber; *in = *out = 0; *mps = 0; }
        } else if (matching && d[1] == USB_B_DESCRIPTOR_TYPE_ENDPOINT) {
            if (d[0] < sizeof(usb_ep_desc_t)) return false;
            const usb_ep_desc_t *e = (const usb_ep_desc_t *)d;
            if ((e->bmAttributes & 3) != USB_TRANSFER_TYPE_INTR) continue;
            if (e->bEndpointAddress & 0x80) {
                *in = e->bEndpointAddress;
                *mps = e->wMaxPacketSize & 0x7ff;
            } else *out = e->bEndpointAddress;
        }
    }
    return *in && *out && *mps >= 18;
}

static void open_pad(uint8_t address)
{
    if (s_pad.dev) return;
    usb_device_handle_t dev;
    esp_err_t err = usb_host_device_open(s_client, address, &dev);
    if (err != ESP_OK) { ESP_LOGW(TAG, "open device %u: %s", address, esp_err_to_name(err)); return; }
    const usb_device_desc_t *dd = NULL;
    const usb_config_desc_t *cfg = NULL;
    uint8_t iface = 0, in = 0, out = 0;
    uint16_t mps = 0;
    err = usb_host_get_device_descriptor(dev, &dd);
    if (err == ESP_OK) err = usb_host_get_active_config_descriptor(dev, &cfg);
    if (err != ESP_OK || dd->idVendor != 0x0e6f || dd->idProduct != 0x02ea ||
        !find_interface(cfg, &iface, &in, &out, &mps)) {
        if (err != ESP_OK) ESP_LOGW(TAG, "device descriptors: %s", esp_err_to_name(err));
        err = usb_host_device_close(s_client, dev);
        if (err != ESP_OK) ESP_LOGW(TAG, "device close: %s", esp_err_to_name(err));
        return;
    }
    pad_t *p = &s_pad;
    *p = (pad_t){ .dev = dev, .address = address, .iface = iface, .in_ep = in, .out_ep = out, .player = -1 };
    err = usb_host_interface_claim(s_client, dev, iface, 0);
    if (err == ESP_OK) { p->claimed = true; err = usb_host_transfer_alloc(mps, 0, &p->in); }
    if (err == ESP_OK) err = usb_host_transfer_alloc(16, 0, &p->out);
    if (err != ESP_OK) { ESP_LOGE(TAG, "controller setup: %s", esp_err_to_name(err)); p->gone = true; return; }
    p->in->device_handle = dev; p->in->bEndpointAddress = in;
    p->in->callback = in_done; p->in->context = p; p->in->num_bytes = mps;
    p->out->device_handle = dev; p->out->bEndpointAddress = out;
    p->out->callback = out_done; p->out->context = p;
    p->player = lx_input_pad_attach("PDP Xbox", dd->idVendor, dd->idProduct);
    if (p->player < 0) { ESP_LOGW(TAG, "no free player for PDP controller"); p->gone = true; return; }
    for (unsigned i = 0; i < sizeof(startup_len); i++)
        if (!queue_command(p, startup[i], startup_len[i])) return;
    err = usb_host_transfer_submit(p->in);
    if (err != ESP_OK) { ESP_LOGE(TAG, "controller input submit: %s", esp_err_to_name(err)); p->gone = true; return; }
    ++p->pending;
    ESP_LOGI(TAG, "PDP Xbox controller, player %d", p->player + 1);
}

static void retire_pad(void)
{
    pad_t *p = &s_pad;
    if (!p->closing) {
        p->closing = true;
        if (p->player >= 0) { lx_input_pad_detach(p->player); p->player = -1; }
        if (p->in) {
            esp_err_t e = usb_host_endpoint_halt(p->dev, p->in_ep);
            if (e != ESP_OK) ESP_LOGW(TAG, "input halt: %s", esp_err_to_name(e));
            e = usb_host_endpoint_flush(p->dev, p->in_ep);
            if (e != ESP_OK) ESP_LOGW(TAG, "input flush: %s", esp_err_to_name(e));
        }
        if (p->out) {
            esp_err_t e = usb_host_endpoint_halt(p->dev, p->out_ep);
            if (e != ESP_OK) ESP_LOGW(TAG, "output halt: %s", esp_err_to_name(e));
            e = usb_host_endpoint_flush(p->dev, p->out_ep);
            if (e != ESP_OK) ESP_LOGW(TAG, "output flush: %s", esp_err_to_name(e));
        }
    }
    if (p->pending) return;
    if (p->claimed) {
        esp_err_t e = usb_host_interface_release(s_client, p->dev, p->iface);
        if (e != ESP_OK) ESP_LOGW(TAG, "interface release: %s", esp_err_to_name(e));
    }
    if (p->in) usb_host_transfer_free(p->in);
    if (p->out) usb_host_transfer_free(p->out);
    esp_err_t e = usb_host_device_close(s_client, p->dev);
    if (e != ESP_OK) ESP_LOGW(TAG, "device close: %s", esp_err_to_name(e));
    memset(p, 0, sizeof(*p));
}

static void client_event(const usb_host_client_event_msg_t *event, void *arg)
{
    (void)arg;
    if (event->event == USB_HOST_CLIENT_EVENT_NEW_DEV) {
        if (s_nnew < sizeof(s_new)) s_new[s_nnew++] = event->new_dev.address;
        else ESP_LOGW(TAG, "device arrival queue full");
    } else if (event->event == USB_HOST_CLIENT_EVENT_DEV_GONE && event->dev_gone.dev_hdl == s_pad.dev) {
        s_pad.gone = true;
    }
}

static void client_task(void *arg)
{
    (void)arg;
    uint8_t addresses[8];
    int count = 0;
    esp_err_t err = usb_host_device_addr_list_fill(sizeof(addresses), addresses, &count);
    if (err == ESP_OK) for (int i = 0; i < count; i++) open_pad(addresses[i]);
    else ESP_LOGE(TAG, "list devices: %s", esp_err_to_name(err));
    for (;;) {
        err = usb_host_client_handle_events(s_client, pdMS_TO_TICKS(50));
        if (err != ESP_OK && err != ESP_ERR_TIMEOUT) {
            ESP_LOGE(TAG, "USB client: %s", esp_err_to_name(err));
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        if (s_pad.gone) retire_pad();
        while (s_nnew && !s_pad.dev) open_pad(s_new[--s_nnew]);
        pad_t *p = &s_pad;
        if (p->dev && !p->gone && p->out && !p->out_busy && p->head != p->tail) {
            unsigned slot = p->tail % 8;
            memcpy(p->out->data_buffer, p->commands[slot], p->lengths[slot]);
            p->out->num_bytes = p->lengths[slot];
            err = usb_host_transfer_submit(p->out);
            if (err == ESP_OK) { p->out_busy = true; ++p->pending; }
            else { ESP_LOGE(TAG, "controller output submit: %s", esp_err_to_name(err)); p->gone = true; }
        }
    }
}

esp_err_t lx_input_xboxone_start(void)
{
    const usb_host_client_config_t cfg = {
        .is_synchronous = false, .max_num_event_msg = 8,
        .async = { .client_event_callback = client_event },
    };
    esp_err_t err = usb_host_client_register(&cfg, &s_client);
    if (err != ESP_OK) return err;
    if (xTaskCreate(client_task, "lx_xboxone", 4096, NULL, 6, NULL) == pdPASS) return ESP_OK;
    err = usb_host_client_deregister(s_client);
    if (err != ESP_OK) ESP_LOGE(TAG, "client cleanup: %s", esp_err_to_name(err));
    s_client = NULL;
    return ESP_ERR_NO_MEM;
}
