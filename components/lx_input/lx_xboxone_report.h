/*
 * Xbox One/PDP report format adapted from the S31 launcher, Copyright (c) 2026 Gil Tal.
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
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "papp_abi.h"

typedef struct {
    uint32_t buttons;
    int16_t lx, ly, rx, ry;
    uint16_t lt, rt;
    bool guide;
} lx_xboxone_state_t;

static inline uint16_t lx_xboxone_u16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline int16_t lx_xboxone_invert(int16_t value)
{
    return value == INT16_MIN ? INT16_MAX : (int16_t)-value;
}

/* Preserve guide state across its separate 0x07 report. Invalid reports leave state unchanged. */
static inline bool lx_xboxone_decode(lx_xboxone_state_t *s, const uint8_t *data, size_t len)
{
    if (!s || !data) return false;
    if (len >= 6 && data[0] == 0x07 && data[3] == 2 && !(data[1] & 0xc0)) {
        s->guide = (data[4] & 1) != 0;
        return true;
    }
    if (len < 18 || data[0] != 0x20 || data[1] != 0 || data[3] < 14 || (size_t)data[3] + 4 > len)
        return false;
    uint16_t raw = lx_xboxone_u16(data + 4);
    static const struct { uint16_t bit; uint32_t btn; } map[] = {
        {1u << 2, PAPP_BTN_START}, {1u << 3, PAPP_BTN_SELECT},
        {1u << 4, PAPP_BTN_A}, {1u << 5, PAPP_BTN_B}, {1u << 6, PAPP_BTN_X}, {1u << 7, PAPP_BTN_Y},
        {1u << 8, PAPP_BTN_UP}, {1u << 9, PAPP_BTN_DOWN}, {1u << 10, PAPP_BTN_LEFT}, {1u << 11, PAPP_BTN_RIGHT},
        {1u << 12, PAPP_BTN_L1}, {1u << 13, PAPP_BTN_R1}, {1u << 14, PAPP_BTN_L3}, {1u << 15, PAPP_BTN_R3},
    };
    s->buttons = 0;
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (raw & map[i].bit) s->buttons |= map[i].btn;
    unsigned lt = lx_xboxone_u16(data + 6), rt = lx_xboxone_u16(data + 8);
    if (lt >= 512) s->buttons |= PAPP_BTN_L2;
    if (rt >= 512) s->buttons |= PAPP_BTN_R2;
    s->lt = (uint16_t)((lt > 1023 ? 1023 : lt) * 65535u / 1023);
    s->rt = (uint16_t)((rt > 1023 ? 1023 : rt) * 65535u / 1023);
    s->lx = (int16_t)lx_xboxone_u16(data + 10);
    s->ly = lx_xboxone_invert((int16_t)lx_xboxone_u16(data + 12));
    s->rx = (int16_t)lx_xboxone_u16(data + 14);
    s->ry = lx_xboxone_invert((int16_t)lx_xboxone_u16(data + 16));
    return true;
}
