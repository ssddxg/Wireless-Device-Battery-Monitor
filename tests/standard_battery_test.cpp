// Cross-brand standard HID battery usages and descriptor-driven scaling.
#include "../src/drivers/standard_battery.h"

#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <limits>

int main() {
    using namespace standard_battery;

    // A battery field can be inside a usage range, not only at UsageMin.
    assert(LevelUsage(0x06, 0x20, 0x20) == 0x20);
    assert(LevelUsage(0x06, 0x10, 0x30) == 0x20);
    assert(LevelUsage(0x85, 0x60, 0x70) == 0x64);
    assert(LevelUsage(0x85, 0x65, 0x70) == 0x65);
    assert(LevelUsage(0x85, 0x64, 0x64) == 0x64);
    assert(LevelUsage(0xFF06, 0x10, 0x30) == 0);
    assert(LevelUsage(0x06, 0x21, 0x30) == 0);
    assert(LevelUsage(0x06, 0x30, 0x10) == 0);
    // Charging, discharging, fully charged and AC-present value usages.
    for (unsigned usage : {0x44, 0x45, 0x46, 0xD0}) {
        assert(Contains(0x40, 0xD1, usage));
        assert(!Contains(0x47, 0xCF, usage));
    }

    assert(Percent(0, 0, 100, 8) == 0);
    assert(Percent(63, 0, 100, 8) == 63);
    assert(Percent(100, 0, 100, 8) == 100);
    assert(Percent(255, 0, 100, 8) == -1);  // unavailable/null, not 100%
    assert(Percent(255, 0, 255, 8) == 100); // explicitly declared full-scale
    assert(Percent(512, 0, 1024, 16) == 50);
    assert(Percent(49, 50, 150, 8) == -1);
    assert(Percent(100, 50, 150, 8) == 50);
    assert(Percent(151, 50, 150, 8) == -1);
    assert(Percent(80, 0, 0, 8) == 80);    // percentage without a declared scale
    assert(Percent(255, 0, 0, 8) == -1);
    assert(Percent(5, 10, 0, 8) == -1);   // corrupt descriptor
    assert(Percent(5, 5, 5, 8) == -1);

    // Apple percentage quirk is not the 0..255 scaling used by other devices.
    assert(Percent(63, 0, 255, 8, true) == 63);
    assert(Percent(255, 0, 255, 8, true) == -1);

    // Sign extension and arithmetic must respect HID bit width and not overflow.
    assert(Percent(0xCE, -100, 0, 8) == 50);
    assert(Percent(0xFFFFFFCE, -100, 0, 8) == 50);
    assert(Percent(0x80, -100, 0, 8) == -1);
    assert(Percent(0, -100, 0, 0) == -1);
    assert(Percent(0, -100, 0, 33) == -1);
    assert(Percent(0xFFFFFFFF, 0, std::numeric_limits<std::int32_t>::max(), 32) == -1);
    assert(Percent(0x7FFFFFFF, std::numeric_limits<std::int32_t>::min(),
                   std::numeric_limits<std::int32_t>::max(), 32) == 100);

    std::puts("standard HID battery tests passed");
}
