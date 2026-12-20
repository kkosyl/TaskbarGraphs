#include "Settings.h"
#include "Log.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cwchar>
#include <cwctype>

static wchar_t s_iniPath[MAX_PATH] = {};

static void ResolveIniPath() noexcept {
    if (s_iniPath[0]) return;

    wchar_t exeDir[MAX_PATH]{};
    ::GetModuleFileNameW(nullptr, exeDir, MAX_PATH);
    wchar_t* last = wcsrchr(exeDir, L'\\');
    if (last) *last = L'\0';

    wchar_t candidate[MAX_PATH]{};
    swprintf_s(candidate, L"%s\\TaskbarGraphs.ini", exeDir);

    HANDLE h = ::CreateFileW(candidate, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        ::CloseHandle(h);
        wcscpy_s(s_iniPath, candidate);
        return;
    }

    wchar_t appData[MAX_PATH]{};
    if (SUCCEEDED(::SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, appData))) {
        wchar_t dir[MAX_PATH]{};
        swprintf_s(dir, L"%s\\TaskbarGraphs", appData);
        ::CreateDirectoryW(dir, nullptr);
        swprintf_s(s_iniPath, L"%s\\TaskbarGraphs.ini", dir);
    }
}

static int      ReadInt  (const wchar_t* sec, const wchar_t* key, int def) noexcept {
    return static_cast<int>(::GetPrivateProfileIntW(sec, key, def, s_iniPath));
}
static float    ReadFloat(const wchar_t* sec, const wchar_t* key, float def) noexcept {
    wchar_t buf[64]{};
    ::GetPrivateProfileStringW(sec, key, L"", buf, 64, s_iniPath);
    // A value that isn't a finite number keeps the default rather than reading
    // as 0 (an invisible fill) or NaN (which std::clamp lets through).
    wchar_t* end = nullptr;
    const double v = wcstod(buf, &end);
    if (end == buf || !std::isfinite(v)) return def;
    return static_cast<float>(v);
}
static uint32_t ReadColor(const wchar_t* sec, const wchar_t* key, uint32_t def) noexcept {
    wchar_t buf[32]{};
    ::GetPrivateProfileStringW(sec, key, L"", buf, 32, s_iniPath);
    // A value that isn't hex keeps the default rather than reading as black.
    wchar_t* end = nullptr;
    const unsigned long v = wcstoul(buf, &end, 16);
    if (end == buf) return def;
    return static_cast<uint32_t>(v);
}

static void WriteInt  (const wchar_t* sec, const wchar_t* key, int v) noexcept {
    wchar_t buf[32];
    swprintf_s(buf, L"%d", v);
    ::WritePrivateProfileStringW(sec, key, buf, s_iniPath);
}
static void WriteFloat(const wchar_t* sec, const wchar_t* key, float v) noexcept {
    wchar_t buf[32];
    swprintf_s(buf, L"%.3f", v);
    ::WritePrivateProfileStringW(sec, key, buf, s_iniPath);
}
static void WriteColor(const wchar_t* sec, const wchar_t* key, uint32_t v) noexcept {
    wchar_t buf[16];
    swprintf_s(buf, L"%06X", v);
    ::WritePrivateProfileStringW(sec, key, buf, s_iniPath);
}

void SettingsIO::Load(Settings& s) noexcept {
    ResolveIniPath();

    s.updateIntervalMs = std::clamp(ReadInt(L"General", L"UpdateIntervalMs", 1000), 250, 10000);
    s.historySeconds   = std::clamp(ReadInt(L"General", L"HistorySeconds",   60),   5,   600);
    s.startWithWindows = ReadInt(L"General", L"StartWithWindows", 0) != 0;
    s.pauseWhenLocked  = ReadInt(L"Advanced", L"PauseWhenLocked",  1) != 0;

    int legacyW = ReadInt(L"Appearance", L"GraphWidthLogical", 160);
    s.cpuWidthLogical = std::clamp(ReadInt(L"Appearance", L"CpuWidthLogical", legacyW / 2), 20, 400);
    s.ramWidthLogical = std::clamp(ReadInt(L"Appearance", L"RamWidthLogical", legacyW / 2), 20, 400);

    s.stackedLayout = ReadInt(L"Appearance", L"StackedLayout", 0) != 0;
    s.graphGapLogical = std::clamp(ReadInt(L"Appearance", L"GraphGapLogical", 6), 0, 40);
    s.fillAlpha     = std::clamp(ReadFloat(L"Appearance", L"FillAlpha", 0.55f), 0.f, 1.f);

    s.cpuColor        = ReadColor(L"Appearance", L"CpuColor",    0x0078D4u);
    s.cpuGradient     = ReadInt  (L"Appearance", L"CpuGradient", 0) != 0;
    s.cpuGradColors[0] = ReadColor(L"Appearance", L"CpuGradCol0", 0x0050A0u);
    s.cpuGradColors[1] = ReadColor(L"Appearance", L"CpuGradCol1", 0x0078D4u);
    s.cpuGradColors[2] = ReadColor(L"Appearance", L"CpuGradCol2", 0x00A8E0u);
    s.cpuGradColors[3] = ReadColor(L"Appearance", L"CpuGradCol3", 0x40C8FFu);

    s.ramColor        = ReadColor(L"Appearance", L"RamColor",    0x00B294u);
    s.ramGradient     = ReadInt  (L"Appearance", L"RamGradient", 0) != 0;
    s.ramGradColors[0] = ReadColor(L"Appearance", L"RamGradCol0", 0x007060u);
    s.ramGradColors[1] = ReadColor(L"Appearance", L"RamGradCol1", 0x00B294u);
    s.ramGradColors[2] = ReadColor(L"Appearance", L"RamGradCol2", 0x00D0A8u);
    s.ramGradColors[3] = ReadColor(L"Appearance", L"RamGradCol3", 0x40F0C0u);

    s.pagesReadColor    = ReadColor(L"Appearance", L"PagesReadColor", ReadColor(L"Appearance", L"PageFileColor", 0xD46000u));
    s.pagesWrittenColor = ReadColor(L"Appearance", L"PagesWrittenColor", 0xB146C2u);
    s.showPagesRead     = ReadInt  (L"Appearance", L"ShowPagesRead",    1) != 0;
    s.showPagesWritten  = ReadInt  (L"Appearance", L"ShowPagesWritten", 1) != 0;
    s.smoothGraph   = ReadInt  (L"Appearance", L"SmoothGraph", 0) != 0;

    s.showLabel     = ReadInt  (L"Labels", L"ShowLabel",   0) != 0;
    s.labelFontSize = std::clamp(ReadInt(L"Labels", L"FontSize", 8), 6, 24);
    s.labelColor    = ReadColor(L"Labels", L"LabelColor", 0xFFFFFFu);
    s.labelPosition = std::clamp(ReadInt(L"Labels", L"Position", 0), 0, 3);

    s.offsetRight = std::clamp(ReadInt(L"Taskbar", L"OffsetRight", 10),  0, 400);
    s.offsetLeft  = std::clamp(ReadInt(L"Taskbar", L"OffsetLeft",  160), 0, 400);
    s.alignment   = std::clamp(ReadInt(L"Taskbar", L"Alignment",   0),   0, 2);

    s.logLevel = std::clamp(ReadInt(L"Advanced", L"LogLevel", 2), 0, 4);
}

void SettingsIO::Save(const Settings& s) noexcept {
    ResolveIniPath();

    WriteInt(L"General",  L"UpdateIntervalMs",  s.updateIntervalMs);
    WriteInt(L"General",  L"HistorySeconds",    s.historySeconds);
    WriteInt(L"General",  L"StartWithWindows",  s.startWithWindows ? 1 : 0);
    WriteInt(L"Advanced", L"PauseWhenLocked",   s.pauseWhenLocked  ? 1 : 0);

    WriteInt  (L"Appearance", L"CpuWidthLogical", s.cpuWidthLogical);
    WriteInt  (L"Appearance", L"RamWidthLogical", s.ramWidthLogical);
    WriteInt  (L"Appearance", L"StackedLayout",   s.stackedLayout ? 1 : 0);
    WriteInt  (L"Appearance", L"GraphGapLogical", s.graphGapLogical);
    WriteFloat(L"Appearance", L"FillAlpha",       s.fillAlpha);

    WriteColor(L"Appearance", L"CpuColor",    s.cpuColor);
    WriteInt  (L"Appearance", L"CpuGradient", s.cpuGradient ? 1 : 0);
    WriteColor(L"Appearance", L"CpuGradCol0", s.cpuGradColors[0]);
    WriteColor(L"Appearance", L"CpuGradCol1", s.cpuGradColors[1]);
    WriteColor(L"Appearance", L"CpuGradCol2", s.cpuGradColors[2]);
    WriteColor(L"Appearance", L"CpuGradCol3", s.cpuGradColors[3]);

    WriteColor(L"Appearance", L"RamColor",    s.ramColor);
    WriteInt  (L"Appearance", L"RamGradient", s.ramGradient ? 1 : 0);
    WriteColor(L"Appearance", L"RamGradCol0", s.ramGradColors[0]);
    WriteColor(L"Appearance", L"RamGradCol1", s.ramGradColors[1]);
    WriteColor(L"Appearance", L"RamGradCol2", s.ramGradColors[2]);
    WriteColor(L"Appearance", L"RamGradCol3", s.ramGradColors[3]);

    WriteColor(L"Appearance", L"PagesReadColor",    s.pagesReadColor);
    WriteColor(L"Appearance", L"PagesWrittenColor", s.pagesWrittenColor);
    WriteInt  (L"Appearance", L"ShowPagesRead",     s.showPagesRead    ? 1 : 0);
    WriteInt  (L"Appearance", L"ShowPagesWritten",  s.showPagesWritten ? 1 : 0);
    WriteInt  (L"Appearance", L"SmoothGraph",   s.smoothGraph  ? 1 : 0);

    WriteInt  (L"Labels", L"ShowLabel",   s.showLabel ? 1 : 0);
    WriteInt  (L"Labels", L"FontSize",    s.labelFontSize);
    WriteColor(L"Labels", L"LabelColor", s.labelColor);
    WriteInt  (L"Labels", L"Position",   s.labelPosition);

    WriteInt(L"Taskbar",  L"OffsetRight", s.offsetRight);
    WriteInt(L"Taskbar",  L"OffsetLeft",  s.offsetLeft);
    WriteInt(L"Taskbar",  L"Alignment",   s.alignment);

    WriteInt(L"Advanced", L"LogLevel", s.logLevel);
}

const wchar_t* SettingsIO::IniPath() noexcept {
    ResolveIniPath();
    return s_iniPath;
}

bool SettingsIO::SetIniPath(const wchar_t* path) noexcept {
    if (!path || !path[0]) {
        s_iniPath[0] = L'\0';
        return true;
    }
    // Absolute means a drive root ("C:\...") or a UNC / device path ("\\...").
    const bool absolute =
        (iswalpha(path[0]) && path[1] == L':' && (path[2] == L'\\' || path[2] == L'/')) ||
        (path[0] == L'\\' && path[1] == L'\\');
    if (!absolute || wcslen(path) >= MAX_PATH) return false;

    wcscpy_s(s_iniPath, path);
    return true;
}
