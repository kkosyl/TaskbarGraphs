#pragma once
#include <cstdint>

struct Settings {
    // [General]
    int  updateIntervalMs   = 1000;
    int  historySeconds     = 60;
    bool startWithWindows   = false;
    bool pauseWhenLocked    = true;

    // [Appearance]
    int   cpuWidthLogical   = 80;
    int   ramWidthLogical   = 80;
    bool  stackedLayout     = false;
    // Transparent gap between the CPU and RAM graphs, in logical pixels.
    int   graphGapLogical   = 6;
    float fillAlpha         = 0.55f;

    // CPU colors (0x00RRGGBB): solid + optional 4-step height-based gradient
    uint32_t cpuColor           = 0x0078D4u;
    bool     cpuGradient        = false;
    uint32_t cpuGradColors[4]   = { 0x0050A0u, 0x0078D4u, 0x00A8E0u, 0x40C8FFu };

    // RAM colors
    uint32_t ramColor           = 0x00B294u;
    bool     ramGradient        = false;
    uint32_t ramGradColors[4]   = { 0x007060u, 0x00B294u, 0x00D0A8u, 0x40F0C0u };

    // Paging series in the RAM graph: pages read/s and pages written/s,
    // translucent areas drawn over the RAM area.
    uint32_t pagesReadColor     = 0xD46000u;
    uint32_t pagesWrittenColor  = 0xB146C2u;
    bool     showPagesRead      = true;
    bool     showPagesWritten   = true;

    bool     smoothGraph        = false;

    // [Labels]
    bool     showLabel      = false;
    int      labelFontSize  = 8;      // pt
    uint32_t labelColor     = 0xFFFFFFu;
    int      labelPosition  = 0;      // 0=TL, 1=TR, 2=BL, 3=BR

    // [Taskbar]
    int  offsetRight        = 10;
    int  offsetLeft         = 160;
    int  alignment          = 0;      // 0=auto, 1=left, 2=right

    // [Advanced]
    int  logLevel           = 2;
};

namespace SettingsIO {
    void Load(Settings& s) noexcept;
    void Save(const Settings& s) noexcept;
    const wchar_t* IniPath() noexcept;

    // Use this absolute path instead of resolving one next to the exe or in
    // %LOCALAPPDATA%; nullptr or an empty string goes back to resolving it.
    // A relative path (which the profile API would resolve inside %WINDIR%) or
    // one of MAX_PATH characters or more is rejected: the call returns false and
    // the current path is kept. Used by the tests so they never touch the real
    // settings file.
    [[nodiscard]] bool SetIniPath(const wchar_t* path) noexcept;
}
