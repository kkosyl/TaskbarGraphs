#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "core/Settings.h"

// Shows the modal settings dialog.
// Returns true if the user clicked OK or Apply (caller should reload settings).
bool ShowSettingsDialog(HWND hwndParent, Settings& s) noexcept;
