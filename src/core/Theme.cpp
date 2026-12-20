#include "Theme.h"
#include "Log.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

uint32_t Theme::AccentColor() noexcept {
    HKEY hKey = nullptr;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\DWM",
            0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return 0x0078D4u;

    DWORD colorVal = 0;
    DWORD sz = sizeof(colorVal);
    ::RegQueryValueExW(hKey, L"AccentColor", nullptr, nullptr,
                       reinterpret_cast<LPBYTE>(&colorVal), &sz);
    ::RegCloseKey(hKey);

    // AccentColor is ABGR in the registry; convert to 0x00RRGGBB
    uint8_t b = static_cast<uint8_t>((colorVal >>  0) & 0xFF);
    uint8_t g = static_cast<uint8_t>((colorVal >>  8) & 0xFF);
    uint8_t r = static_cast<uint8_t>((colorVal >> 16) & 0xFF);
    return (static_cast<uint32_t>(r) << 16) |
           (static_cast<uint32_t>(g) <<  8) |
            static_cast<uint32_t>(b);
}

bool Theme::IsDarkMode() noexcept {
    HKEY hKey = nullptr;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return false;

    DWORD val = 1;
    DWORD sz  = sizeof(val);
    ::RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr,
                       reinterpret_cast<LPBYTE>(&val), &sz);
    ::RegCloseKey(hKey);
    return val == 0;
}
