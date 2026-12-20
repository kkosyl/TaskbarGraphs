#include "DarkMode.h"
#include <uxtheme.h>
#include <dwmapi.h>
#include <cwchar>
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "dwmapi.lib")

// Windows has no public API for dark-mode common controls. The two uxtheme
// ordinals below are what every dark-mode Win32 app uses; if either is missing
// (older Windows, or Microsoft renumbers them) we report Enabled() == false and
// leave the dialog light, rather than producing a half-dark, unreadable one.
namespace {

enum class PreferredAppMode { Default = 0, AllowDark = 1, ForceDark = 2, ForceLight = 3 };

using FnSetPreferredAppMode    = PreferredAppMode (WINAPI*)(PreferredAppMode);
using FnAllowDarkModeForWindow = BOOL             (WINAPI*)(HWND, BOOL);

FnSetPreferredAppMode    g_setPreferredAppMode    = nullptr;
FnAllowDarkModeForWindow g_allowDarkModeForWindow = nullptr;

bool    g_probed    = false;
bool    g_available = false;
HBRUSH  g_bgBrush   = nullptr;
HBRUSH  g_ctlBrush  = nullptr;
// Latched by Apply() so the per-paint WM_CTLCOLOR* path never touches the
// registry. Re-evaluated for each dialog, which is when the theme can change.
bool    g_dialogDark = false;

constexpr COLORREF kBack    = RGB(32,  32,  32);   // dialog background
constexpr COLORREF kCtlBack = RGB(43,  43,  43);   // edits / lists
constexpr COLORREF kText    = RGB(240, 240, 240);

void Probe() noexcept {
    if (g_probed) return;
    g_probed = true;

    HMODULE ux = ::GetModuleHandleW(L"uxtheme.dll");
    if (!ux)
        ux = ::LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!ux) return;

    // Ordinal 133 = AllowDarkModeForWindow, 135 = SetPreferredAppMode
    // (on 1809 ordinal 135 is AllowDarkModeForApp(BOOL), and AllowDark == TRUE
    // happens to be the correct argument there too).
    g_allowDarkModeForWindow = reinterpret_cast<FnAllowDarkModeForWindow>(
        ::GetProcAddress(ux, MAKEINTRESOURCEA(133)));
    g_setPreferredAppMode = reinterpret_cast<FnSetPreferredAppMode>(
        ::GetProcAddress(ux, MAKEINTRESOURCEA(135)));

    g_available = g_allowDarkModeForWindow && g_setPreferredAppMode;
    if (!g_available) return;

    g_setPreferredAppMode(PreferredAppMode::AllowDark);
    g_bgBrush  = ::CreateSolidBrush(kBack);
    g_ctlBrush = ::CreateSolidBrush(kCtlBack);
    if (!g_bgBrush || !g_ctlBrush) g_available = false;
}

void ApplyToChild(HWND hChild) noexcept {
    wchar_t cls[64]{};
    if (!::GetClassNameW(hChild, cls, 64)) return;

    g_allowDarkModeForWindow(hChild, TRUE);

    if (::_wcsicmp(cls, L"Button") == 0) {
        const LONG style = ::GetWindowLongW(hChild, GWL_STYLE);
        if ((style & BS_TYPEMASK) == BS_GROUPBOX) {
            // No dark group-box part exists in any theme. Strip theming so the
            // control honours our WM_CTLCOLORSTATIC colours instead of drawing
            // dark text on a dark background.
            ::SetWindowTheme(hChild, L"", L"");
        } else {
            ::SetWindowTheme(hChild, L"DarkMode_Explorer", nullptr);
        }
    } else if (::_wcsicmp(cls, L"ComboBox") == 0 || ::_wcsicmp(cls, L"Edit") == 0) {
        ::SetWindowTheme(hChild, L"DarkMode_CFD", nullptr);
    } else if (::_wcsicmp(cls, L"msctls_trackbar32") == 0) {
        // The thumb/channel stay themed; the background comes from the parent
        // via WM_CTLCOLORSTATIC.
        ::SetWindowTheme(hChild, L"DarkMode_Explorer", nullptr);
    }
    // "Static" needs nothing here - WM_CTLCOLORSTATIC covers it.

    ::SendMessageW(hChild, WM_THEMECHANGED, 0, 0);
}

} // namespace

bool DarkMode::IsActive() noexcept {
    HKEY hKey = nullptr;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return false;
    DWORD val = 1, sz = sizeof(val), type = 0;
    const bool ok = ::RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, &type,
                                       reinterpret_cast<LPBYTE>(&val), &sz)
                    == ERROR_SUCCESS && type == REG_DWORD;
    ::RegCloseKey(hKey);
    return ok && val == 0;
}

bool DarkMode::Enabled() noexcept {
    if (!IsActive()) return false;
    Probe();
    return g_available;
}

void DarkMode::Apply(HWND hDlg) noexcept {
    g_dialogDark = Enabled();
    if (!hDlg || !g_dialogDark) return;

    g_allowDarkModeForWindow(hDlg, TRUE);
    ::SetWindowTheme(hDlg, L"DarkMode_Explorer", nullptr);

    // Dark title bar. Attribute 20 on current builds, 19 on 1809-1903.
    BOOL dark = TRUE;
    if (FAILED(::DwmSetWindowAttribute(hDlg, 20, &dark, sizeof(dark))))
        ::DwmSetWindowAttribute(hDlg, 19, &dark, sizeof(dark));

    for (HWND h = ::GetWindow(hDlg, GW_CHILD); h; h = ::GetWindow(h, GW_HWNDNEXT))
        ApplyToChild(h);

    ::RedrawWindow(hDlg, nullptr, nullptr,
                   RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

INT_PTR DarkMode::HandleCtlColor(UINT msg, WPARAM wParam) noexcept {
    if (!g_dialogDark) return 0;

    HDC hdc = reinterpret_cast<HDC>(wParam);
    ::SetTextColor(hdc, kText);

    switch (msg) {
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        ::SetBkColor(hdc, kCtlBack);
        return reinterpret_cast<INT_PTR>(g_ctlBrush);

    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        ::SetBkColor(hdc, kBack);
        return reinterpret_cast<INT_PTR>(g_bgBrush);

    default:
        return 0;
    }
}
