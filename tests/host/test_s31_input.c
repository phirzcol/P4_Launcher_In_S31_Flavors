#ifdef _MSC_VER
#define __attribute__(x)
#endif
#include "lx_tilt_button.h"
#include "lx_xboxone_report.h"
#include <assert.h>

static void tilt_test(void)
{
    lx_tilt_button_t b = {0};
    assert(!lx_tilt_button_update(&b, false, true, 0));
    assert(!lx_tilt_button_update(&b, true, true, 100000));
    assert(!lx_tilt_button_update(&b, true, true, 140000));
    assert(!lx_tilt_button_update(&b, false, true, 200000));
    assert(!lx_tilt_button_update(&b, false, true, 240000));
    assert(!lx_tilt_button_update(&b, false, true, 590000));
    assert(lx_tilt_button_update(&b, false, true, 590001) == LX_TILT_CLICK);
    assert(!lx_tilt_button_update(&b, true, true, 700000));
    assert(!lx_tilt_button_update(&b, true, true, 740000));
    assert(lx_tilt_button_update(&b, true, true, 1640000) == LX_TILT_HOME_DOWN);
    assert(!lx_tilt_button_update(&b, false, true, 1700000));
    assert(lx_tilt_button_update(&b, false, true, 1740000) == LX_TILT_HOME_UP);
    assert(!lx_tilt_button_update(&b, false, true, 2200000));

    assert(!lx_tilt_button_update(&b, true, true, 2300000));
    assert(!lx_tilt_button_update(&b, true, true, 2340000));
    assert(!lx_tilt_button_update(&b, false, true, 2400000));
    assert(!lx_tilt_button_update(&b, false, true, 2440000));
    assert(!lx_tilt_button_update(&b, true, true, 2500000));
    assert(!lx_tilt_button_update(&b, true, true, 2540000));
    assert(!lx_tilt_button_update(&b, false, true, 2600000));
    assert(lx_tilt_button_update(&b, false, true, 2640000) == LX_TILT_DRAG_CHANGE && b.dragging);
    assert(!lx_tilt_button_update(&b, true, true, 2700000));
    assert(!lx_tilt_button_update(&b, true, true, 2740000));
    assert(lx_tilt_button_update(&b, true, true, 3640000) == (LX_TILT_HOME_DOWN | LX_TILT_DRAG_CHANGE));
    assert(!b.dragging);
    assert(!lx_tilt_button_update(&b, false, true, 3700000));
    assert(lx_tilt_button_update(&b, false, true, 3740000) == LX_TILT_HOME_UP);

    lx_tilt_button_t held = {0};
    assert(!lx_tilt_button_update(&held, true, true, 0));
    assert(!lx_tilt_button_update(&held, true, true, 40000));
    assert(!lx_tilt_button_update(&held, false, true, 100000));
    assert(!lx_tilt_button_update(&held, false, true, 140000));
    assert(!lx_tilt_button_update(&held, false, true, 600000));
    assert(!lx_tilt_button_update(&held, true, false, 700000));
    assert(!lx_tilt_button_update(&held, true, false, 740000));
    assert(lx_tilt_button_update(&held, true, false, 1640000) == LX_TILT_HOME_DOWN);
}

static void xbox_test(void)
{
    lx_xboxone_state_t s = {0};
    uint8_t input[18] = {0x20, 0, 0, 14, 0x10, 0x11, 0x00, 0x02, 0xff, 0x03,
                         0x34, 0x12, 0x00, 0x80, 0xff, 0x7f, 0xff, 0x7f};
    assert(!lx_xboxone_decode(&s, input, 17));
    assert(!s.buttons);
    assert(lx_xboxone_decode(&s, input, sizeof(input)));
    assert((s.buttons & (PAPP_BTN_A | PAPP_BTN_UP | PAPP_BTN_L1 | PAPP_BTN_L2 | PAPP_BTN_R2)) ==
           (PAPP_BTN_A | PAPP_BTN_UP | PAPP_BTN_L1 | PAPP_BTN_L2 | PAPP_BTN_R2));
    assert(s.lt == 512u * 65535u / 1023 && s.rt == 65535);
    assert(s.lx == 0x1234 && s.ly == INT16_MAX && s.rx == INT16_MAX && s.ry == -32767);
    const uint8_t guide[] = {7, 0x10, 42, 2, 1, 0};
    assert(lx_xboxone_decode(&s, guide, sizeof(guide)) && s.guide);
    assert(lx_xboxone_decode(&s, input, sizeof(input)) && s.guide);
    input[3] = 15;
    assert(!lx_xboxone_decode(&s, input, sizeof(input)) && s.guide && s.lx == 0x1234);
    uint8_t release[] = {7, 0, 1, 2, 0, 0};
    assert(lx_xboxone_decode(&s, release, sizeof(release)) && !s.guide);
}

int main(void)
{
    tilt_test();
    xbox_test();
    return 0;
}
