#pragma once
#include <cstdint>
#include <windows.h>

namespace Theme {
    // Returns the current Windows accent color as 0x00RRGGBB.
    uint32_t AccentColor() noexcept;

    // True if the system is in dark mode.
    bool IsDarkMode() noexcept;

    // Premultiplied alpha composite: pack ARGB with given alpha 0-255.
    inline uint32_t PremulArgb(uint32_t rgb, uint8_t alpha) noexcept {
        uint8_t a = alpha;
        uint8_t r = static_cast<uint8_t>((((rgb >> 16) & 0xFF) * a) / 255);
        uint8_t g = static_cast<uint8_t>((((rgb >>  8) & 0xFF) * a) / 255);
        uint8_t b = static_cast<uint8_t>((( rgb        & 0xFF) * a) / 255);
        // BGRA in memory for GDI DIB (little-endian: B,G,R,A)
        return (static_cast<uint32_t>(a) << 24) |
               (static_cast<uint32_t>(r) << 16) |
               (static_cast<uint32_t>(g) <<  8) |
                static_cast<uint32_t>(b);
    }
}
