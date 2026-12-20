#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace DarkMode {
    // Returns true if the OS is currently in dark app mode.
    bool IsActive() noexcept;

    // True only if dark mode is on AND the uxtheme entry points needed to make
    // the controls render dark are available. When this is false we leave the
    // dialog completely alone rather than half-theming it.
    bool Enabled() noexcept;

    // Apply dark theming to a dialog and all its children. No-op unless
    // Enabled(). Call from WM_INITDIALOG.
    void Apply(HWND hDlg) noexcept;

    // WM_CTLCOLOR* helper. Pass the message and its wParam (the HDC); returns a
    // value to return from the dialog proc, or 0 if the caller should fall
    // through to the default handling.
    INT_PTR HandleCtlColor(UINT msg, WPARAM wParam) noexcept;
}
