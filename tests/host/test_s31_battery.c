#include "battery_percentage.h"

int main(void)
{
    static const struct { uint16_t mv; unsigned percent; } cases[] = {
        {0, 0}, {3249, 0}, {3250, 0}, {3254, 0}, {3255, 1},
        {3735, 50}, {4215, 99}, {4216, 100}, {4220, 100}, {65535, 100},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        if (battery_voltage_percentage(cases[i].mv) != cases[i].percent) return (int)i + 1;
    }
    return 0;
}
