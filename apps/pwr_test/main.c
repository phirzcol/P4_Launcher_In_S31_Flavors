/*
 * pwr_test: the PWR interface (battery and charging). Reads the battery, turns charging off and reads again
 * (what stock P4 Launcher left the Tab5 in), turns it back on and reads again, over a few seconds each; then
 * leaves it off so the launcher's end-of-run restore can be seen in its log ("charging back on after the app").
 *   no args : that
 *   "watch" : just reads it every 2 s until stopped
 */
#include "papp/papp.h"
#include <string.h>

PAPP_MANIFEST(.id = "test.pwr", .name = "PWR test", .version = PAPP_APP_VERSION, .main_stack = 8192,
              .flags = PAPP_MF_HIDDEN);

static bool show(const papp_if_pwr_t *p, const char *when)
{
    papp_battery_t battery;
    int result = papp_battery_read(&battery);
    if (result == PAPP_E_OK && battery.percent < 0)
        papp_log("%s: battery %ld mV, percentage unknown\n", when, (long)battery.cell_mv);
    else if (result == PAPP_E_OK)
        papp_log("%s: battery %ld mV, %d%% (voltage estimate)\n", when, (long)battery.cell_mv, battery.percent);
    else
        papp_log("%s: voltage reading unavailable (%d)\n", when, result);
    papp_power_t s;
    result = p->read(&s);
    if (result != PAPP_E_OK) { papp_log("%s: charger status unavailable (%d)\n", when, result); return false; }
    papp_log("%s: pack %ld mV (cell %ld), %+ld mA, %d%%, charger says %s, charging %s%s\n", when, (long)s.pack_mv,
             (long)s.cell_mv, (long)s.ma, s.percent, s.charging ? "CHARGING" : "not charging",
             s.charge_enabled ? "allowed" : "off", s.can_switch ? "" : " (cannot switch)");
    return s.can_switch;
}

/* A few readings a second apart: the charger takes a moment to start and stop. */
static void settle(const papp_if_pwr_t *p, const char *when)
{
    for (int i = 0; i < 4 && !papp_exit_requested(); i++) { papp_delay_ms(1000); show(p, when); }
}

int main(int argc, char **argv)
{
    const papp_if_pwr_t *p = papp_pwr();
    if (!p) { papp_log("no PWR interface in this launcher\n"); return 2; }
    if (argc > 1 && !strcmp(argv[1], "watch")) {
        while (!papp_exit_requested()) { show(p, "now"); papp_delay_ms(2000); }
        return 0;
    }
    if (!show(p, "as found")) {
        papp_log("charger switching unavailable; not changing it\n");
        return 0;
    }
    int result = p->set_charge(false);
    papp_log("set_charge(off): %d\n", result);
    if (result != PAPP_E_OK) return 1;
    settle(p, "charging off");
    result = p->set_charge(true);
    papp_log("set_charge(on): %d\n", result);
    if (result != PAPP_E_OK) return 1;
    settle(p, "charging on");
    papp_log("set_charge(off) and leaving: the launcher should turn it back on\n");
    result = p->set_charge(false);
    if (result != PAPP_E_OK) papp_log("set_charge(off) failed: %d\n", result);
    return result == PAPP_E_OK ? 0 : 1;
}
