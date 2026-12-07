/* MSVC: force-include this file when compiling lx_svc_pwr.c; GCC: compile both files. */
#ifdef _MSC_VER
#define __attribute__(x)
#define __ATOMIC_SEQ_CST 0
#define __atomic_add_fetch(p, n, order) (*(p) += (n))
#define __atomic_sub_fetch(p, n, order) (*(p) -= (n))
#endif
#include "papp_abi.h"
#include "bsp.h"
#include "battery_percentage.h"
#include <assert.h>

volatile uint32_t lx_svc_busy_count;
static int voltage;
static const bsp_info_t info = { 0 };
const bsp_info_t *bsp_info(void) { return &info; }
int bsp_battery_mv(void) { assert(lx_svc_busy_count == 1); return voltage; }
int bsp_battery_percent(int mv)
{
    assert(lx_svc_busy_count == 1);
    return battery_voltage_percentage((uint16_t)mv);
}
extern const papp_if_pwr_t lx_if_pwr;

int main(void)
{
    papp_battery_t battery = { .cell_mv = -7, .percent = -7 };
    papp_power_t old = { .cell_mv = -7, .charging = 77, .charge_enabled = 77 };
    assert(lx_if_pwr.hdr.version == 2);
    assert(lx_if_pwr.read_battery(NULL) == PAPP_E_ARG);
    assert(lx_if_pwr.read(&old) == PAPP_E_UNSUPPORTED);
    assert(old.cell_mv == -7 && old.charging == 77 && old.charge_enabled == 77);
    voltage = -1;
    assert(lx_if_pwr.read_battery(&battery) == PAPP_E_UNSUPPORTED);
    voltage = 0;
    assert(lx_if_pwr.read_battery(&battery) == PAPP_E_UNSUPPORTED);
    assert(battery.cell_mv == -7 && battery.percent == -7);
    voltage = 3735;
    assert(lx_if_pwr.read_battery(&battery) == PAPP_E_OK);
    assert(battery.cell_mv == 3735 && battery.percent == 50);
    assert(lx_svc_busy_count == 0);
    return 0;
}
