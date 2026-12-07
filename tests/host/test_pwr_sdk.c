/* MSVC: force-include this file when compiling papp_api.c; GCC: compile both files. */
#ifdef _MSC_VER
#define __attribute__(x)
#endif
#include "papp/papp.h"
#include <assert.h>
#include <stddef.h>
#include <stdlib.h>

extern papp_import_t __papp_imports[];

void papp_exit(int code) { (void)code; abort(); }
void papp_rt_thread_end(void) {}

typedef struct {
    papp_iface_hdr_t hdr;
    int (*read)(papp_power_t *);
    int (*set_charge)(bool);
} pwr_v1_t;

static int read_result;
static int v1_calls;
static int v2_calls;

static int read_v1(papp_power_t *out)
{
    v1_calls++;
    if (read_result == PAPP_E_OK)
        *out = (papp_power_t){ .cell_mv = 3800, .percent = 58 };
    return read_result;
}

static int read_v2(papp_battery_t *out)
{
    v2_calls++;
    if (read_result == PAPP_E_OK)
        *out = (papp_battery_t){ .cell_mv = 3735, .percent = 50 };
    return read_result;
}

int main(void)
{
    assert(offsetof(papp_if_pwr_t, read_battery) == sizeof(pwr_v1_t));
    assert(__papp_imports[11].min_version == 1);
    papp_battery_t out = { .cell_mv = -7, .percent = -7 };
    assert(papp_battery_read(NULL) == PAPP_E_ARG);
    assert(papp_battery_read(&out) == PAPP_E_UNSUPPORTED);
    assert(out.cell_mv == -7 && out.percent == -7);

    pwr_v1_t old = { .hdr = { PAPP_IF_PWR, 1, sizeof(old) }, .read = read_v1 };
    __papp_imports[11].iface = &old;
    assert(papp_battery_read(&out) == PAPP_E_OK);
    assert(out.cell_mv == 3800 && out.percent == 58 && v1_calls == 1);
    read_result = PAPP_E_IO;
    out.cell_mv = -7;
    assert(papp_battery_read(&out) == PAPP_E_IO && out.cell_mv == -7);

    papp_if_pwr_t current = { .hdr = { PAPP_IF_PWR, 2, sizeof(current) },
                              .read = read_v1, .read_battery = read_v2 };
    __papp_imports[11].iface = &current;
    read_result = PAPP_E_OK;
    assert(papp_battery_read(&out) == PAPP_E_OK);
    assert(out.cell_mv == 3735 && out.percent == 50 && v2_calls == 1 && v1_calls == 2);
    read_result = PAPP_E_UNSUPPORTED;
    out.cell_mv = -7;
    assert(papp_battery_read(&out) == PAPP_E_UNSUPPORTED && out.cell_mv == -7 && v1_calls == 2);
    current.hdr.size = sizeof(pwr_v1_t);
    read_result = PAPP_E_OK;
    assert(papp_battery_read(&out) == PAPP_E_UNSUPPORTED && v1_calls == 2);
    current.hdr.size = sizeof(current);
    current.read_battery = NULL;
    assert(papp_battery_read(&out) == PAPP_E_UNSUPPORTED && v1_calls == 2);
    current.hdr.version = 1;
    assert(papp_battery_read(&out) == PAPP_E_OK && out.cell_mv == 3800 && v1_calls == 3);
    return 0;
}
