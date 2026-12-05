#pragma once
// USB HID Usage Tables: Generic Device Controls / Battery Strength (06:20),
// and Battery System / Relative and Absolute State Of Charge (85:64 / 85:65).
// These declared standard fields can be read across brands without vendor commands.
#include <cstdint>

namespace standard_battery {

inline bool Contains(std::uint16_t first, std::uint16_t last, std::uint16_t usage) {
    return first <= usage && usage <= last;
}

inline std::uint16_t LevelUsage(std::uint16_t page, std::uint16_t first, std::uint16_t last) {
    if (page == 0x06 && Contains(first, last, 0x20)) return 0x20;
    if (page == 0x85) {
        if (Contains(first, last, 0x64)) return 0x64;  // relative to the current full-charge capacity
        if (Contains(first, last, 0x65)) return 0x65;
    }
    return 0;
}

// HidP_GetUsageValue returns an unsigned field, including for signed descriptors.
// Reject descriptor/null values outside the declared range instead of clamping
// an unavailable reading (e.g. 255 on a 0..100 field) to a fake full battery.
inline int Percent(std::uint32_t raw, std::int32_t minimum, std::int32_t maximum,
                   std::uint16_t bits, bool applePercentQuirk = false) {
    if (applePercentQuirk) return raw <= 100 ? static_cast<int>(raw) : -1;
    if (minimum == 0 && maximum == 0) return raw <= 100 ? static_cast<int>(raw) : -1;
    if (maximum <= minimum) return -1;

    std::int64_t value = raw;
    if (minimum < 0) {
        if (!bits || bits > 32) return -1;
        const std::uint64_t range = std::uint64_t{1} << bits;
        value = raw & (range - 1);
        if (value & (range >> 1)) value -= static_cast<std::int64_t>(range);
    }
    if (value < minimum || value > maximum) return -1;
    return static_cast<int>((value - minimum) * 100 /
                            (static_cast<std::int64_t>(maximum) - minimum));
}

}  // namespace standard_battery
