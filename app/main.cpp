#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <wtsapi32.h>
#include <commctrl.h>
#include <dwmapi.h>
#pragma comment(lib, "wtsapi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "dwmapi.lib")

// Common Controls v6 - required for themed trackbars/comboboxes in the settings
// dialog, and for DarkMode_Explorer theming to have any effect at all.
#pragma comment(linker, "\"/manifestdependency:type='win32' "                  \
                        "name='Microsoft.Windows.Common-Controls' "            \
                        "version='6.0.0.0' processorArchitecture='*' "         \
                        "publicKeyToken='6595b64144ccf1df' language='*'\"")

#include "LayeredWindow.h"
#include "TaskbarTracker.h"
#include "SettingsDialog.h"
#include "DarkMode.h"
#include "resource.h"
#include "version.h"
#include "core/Metrics.h"
#include "core/History.h"
#include "core/Paging.h"
#include "core/Settings.h"
#include "core/Log.h"
#include "core/Theme.h"
#include "render/AreaRenderer.h"

#include <algorithm>
#include <memory>
#include <cstring>
#include <cstdio>
#include <cwchar>

// ── Global app state ──────────────────────────────────────────────────────────
static Settings       g_settings;
static Settings       g_settingsBeforeDialog;   // baseline for live Apply
static History        g_cpuHistory;
static History        g_ramHistory;
// Paging: raw pages/s, plus 0-1 display copies rebuilt per frame against the
// fixed full scale (see RebuildPagingHistories).
static ValueHistory   g_pagesReadRaw;
static ValueHistory   g_pagesWrittenRaw;
static History        g_pagesReadHistory;
static History        g_pagesWrittenHistory;
static LayeredWindow  g_surface;
static TaskbarTracker g_tracker;
// Two windows. g_hwnd is a hidden top-level host that owns the timers, receives
// the shell broadcasts and IPC, and parents the menu and dialogs. g_graph is the
// visible graph: a layered *child* of Shell_TrayWnd (see EnsureGraphWindow). It
// dies whenever Explorer does, so nothing long-lived may hang off it.
static HWND           g_hwnd    = nullptr;
static HWND           g_graph   = nullptr;
static NOTIFYICONDATAW g_nid{};
static bool           g_trayAdded = false;
static bool           g_paused  = false;
static bool           g_graphShown     = false;
static bool           g_drawSuppressed = false;

static UINT  s_taskbarCreated  = 0;
static UINT  s_settingsChanged = 0;

static constexpr UINT kTimerSample  = 1;
static constexpr UINT kTimerSafety  = 2;
// Backstop re-probe of the taskbar, for layout changes the WinEvent hook misses.
static constexpr UINT kSafetyMs     = 2000;
static constexpr UINT kTrayIconId   = 1;
static constexpr UINT kMsgTray      = WM_APP + 10;   // notify-icon callback
static const wchar_t* kMutexName    = L"Local\\TaskbarGraphs.App.Single";
static const wchar_t* kWndClass     = L"TaskbarGraphsClass";
static const wchar_t* kGraphClass   = L"TaskbarGraphsGraph";

// ── Per-monitor DPI awareness ─────────────────────────────────────────────────
// Without this the taskbar RECT we read is virtualised to 96 DPI while the DPI
// we scale our widths by is the real one, so width and height end up on
// different scales and the OS bitmap-stretches our layered surface.
static void EnableDpiAwareness() noexcept {
    if (HMODULE u32 = ::GetModuleHandleW(L"user32.dll")) {
        using FnCtx = BOOL (WINAPI*)(DPI_AWARENESS_CONTEXT);
        auto pCtx = reinterpret_cast<FnCtx>(
            ::GetProcAddress(u32, "SetProcessDpiAwarenessContext"));
        if (pCtx && pCtx(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) return;
    }
    if (HMODULE shcore = ::LoadLibraryW(L"shcore.dll")) {
        using FnAware = HRESULT (WINAPI*)(int);
        auto pAware = reinterpret_cast<FnAware>(
            ::GetProcAddress(shcore, "SetProcessDpiAwareness"));
        if (pAware && SUCCEEDED(pAware(2 /*PROCESS_PER_MONITOR_DPI_AWARE*/))) return;
    }
    ::SetProcessDPIAware();
}

// ── Graph geometry ────────────────────────────────────────────────────────────
// Physical gap between the two graphs. Side by side it is horizontal, stacked it
// is vertical; either way the pixels are simply left untouched, which on a
// premultiplied-alpha layered surface means fully transparent.
static int GetGraphGap(int dpi) noexcept {
    return ::MulDiv(g_settings.graphGapLogical, dpi, 96);
}

static void GetGraphWidths(int dpi, int& cpuW, int& ramW, int& totalW) noexcept {
    cpuW = ::MulDiv(g_settings.cpuWidthLogical, dpi, 96);
    ramW = ::MulDiv(g_settings.ramWidthLogical, dpi, 96);
    if (g_settings.stackedLayout)
        totalW = std::max(cpuW, ramW);
    else
        totalW = cpuW + GetGraphGap(dpi) + ramW;
}

// Single source of truth for where the graph goes. The sample tick and the
// layout-changed path used to compute this independently, which let the window
// oscillate between two positions.
static bool IsVerticalTaskbar(const TaskbarLayout& lay) noexcept {
    return lay.edge == TaskbarEdge::Left || lay.edge == TaskbarEdge::Right;
}

// A left/right taskbar is too narrow for two graphs side by side, so it always
// gets the stacked layout: the taskbar's full width, one graph above the other.
static bool UseStackedLayout(const TaskbarLayout& lay) noexcept {
    return g_settings.stackedLayout || IsVerticalTaskbar(lay);
}

// Height of each graph on a vertical taskbar, where there is no taskbar height
// to borrow. Matches the default horizontal taskbar so the graphs look the same.
static constexpr int kVerticalGraphHLogical = 48;

static bool ComputeGraphRect(const TaskbarLayout& lay, RECT& out) noexcept {
    if (!lay.hTaskbar || ::IsRectEmpty(&lay.rcTaskbar)) return false;

    const int  dpi        = lay.dpi > 0 ? lay.dpi : 96;
    const bool horizontal = !IsVerticalTaskbar(lay);

    int graphW, graphH;
    if (horizontal) {
        int cpuW, ramW;
        GetGraphWidths(dpi, cpuW, ramW, graphW);
        graphH = lay.rcTaskbar.bottom - lay.rcTaskbar.top;
    } else {
        graphW = lay.rcTaskbar.right - lay.rcTaskbar.left;
        graphH = 2 * ::MulDiv(kVerticalGraphHLogical, dpi, 96) + GetGraphGap(dpi);
    }
    if (graphW <= 0 || graphH <= 0) return false;

    // A tray window that exists but reports an empty rect is mid-relayout. Bail
    // out and leave the last presented frame on screen rather than snapping the
    // graph to the taskbar edge and back.
    if (lay.hTrayNotify && ::IsRectEmpty(&lay.rcTrayNotify)) return false;

    const int  offset   = ::MulDiv(g_settings.offsetRight, dpi, 96);
    const bool haveTray = lay.hTrayNotify != nullptr;

    if (horizontal) {
        // Sit immediately left of the notification area; with no tray window to
        // anchor to, fall back to the taskbar's right edge (not its left one).
        const int anchor = haveTray ? lay.rcTrayNotify.left : lay.rcTaskbar.right;
        out.left = anchor - offset - graphW;
        out.top  = lay.rcTaskbar.top;
        if (out.left < lay.rcTaskbar.left) out.left = lay.rcTaskbar.left;
    } else {
        const int anchor = haveTray ? lay.rcTrayNotify.top : lay.rcTaskbar.bottom;
        out.left = lay.rcTaskbar.left;
        out.top  = anchor - offset - graphH;
        if (out.top < lay.rcTaskbar.top) out.top = lay.rcTaskbar.top;
    }
    out.right  = out.left + graphW;
    out.bottom = out.top  + graphH;
    return true;
}

// ── Rendering ─────────────────────────────────────────────────────────────────
// Paging areas are drawn over the RAM area, a bit transparent so it shows through.
static constexpr float   kPagingFillAlpha  = 0.70f;
static constexpr uint8_t kPagingLineAlpha  = 220;

// Scale both paging series against the fixed full scale (see Paging::Rescale).
static void RebuildPagingHistories() noexcept {
    Paging::Rescale(g_pagesReadRaw,     g_pagesWrittenRaw,
                    g_pagesReadHistory, g_pagesWrittenHistory);
}

static void DrawSurface(int dpi, bool stacked) noexcept {
    if (!g_surface.Bits()) return;

    const int w = g_surface.Width();
    const int h = g_surface.Height();

    uint8_t fillA   = static_cast<uint8_t>(g_settings.fillAlpha * 255.f + 0.5f);
    uint8_t pfFillA = static_cast<uint8_t>(kPagingFillAlpha * 255.f + 0.5f);

    RebuildPagingHistories();

    int cpuW, ramW, totalW;
    GetGraphWidths(dpi, cpuW, ramW, totalW);

    // RAM area first, then the paging series blended over it.
    auto ramGraph = [&](uint32_t* dst, int regionW, int regionH) {
        Render::AreaChart(dst, w, regionW, regionH,
                          g_ramHistory, g_settings.ramColor, 255,
                          g_settings.ramColor, fillA,
                          g_settings.ramGradient, g_settings.smoothGraph, true);
        if (g_settings.showPagesRead)
            Render::AreaChart(dst, w, regionW, regionH,
                              g_pagesReadHistory, g_settings.pagesReadColor, kPagingLineAlpha,
                              g_settings.pagesReadColor, pfFillA,
                              false, g_settings.smoothGraph, false, true);
        if (g_settings.showPagesWritten)
            Render::AreaChart(dst, w, regionW, regionH,
                              g_pagesWrittenHistory, g_settings.pagesWrittenColor, kPagingLineAlpha,
                              g_settings.pagesWrittenColor, pfFillA,
                              false, g_settings.smoothGraph, false, true);
    };

    auto label = [&](uint32_t* dst, int regionW, int regionH,
                     const History& hist, const wchar_t* prefix) {
        if (!g_settings.showLabel) return;
        float v = hist.Count() > 0 ? hist.At(hist.Count() - 1) / 255.f : 0.f;
        wchar_t buf[24];
        swprintf_s(buf, L"%s %d%%", prefix, static_cast<int>(v * 100.f + 0.5f));
        Render::RenderLabel(dst, w, regionW, regionH, buf,
                            g_settings.labelColor, g_settings.labelFontSize,
                            g_settings.labelPosition);
    };

    if (stacked) {
        // Never let the gap eat the graphs themselves on a short taskbar.
        const int gap  = std::clamp(GetGraphGap(dpi), 0, std::max(0, h - 4));
        const int cpuH = (h - gap) / 2;
        const int ramH = h - gap - cpuH;
        if (cpuH <= 0 || ramH <= 0) {
            LOG_DBG("DrawSurface bail: stacked h=%d gap=%d cpuH=%d ramH=%d",
                    h, gap, cpuH, ramH);
            return;
        }

        // A resize hands us a zeroed DIB, but a gap that moves within a
        // same-sized surface would otherwise leave the old chart's pixels behind.
        if (gap > 0)
            std::memset(g_surface.Bits() + static_cast<ptrdiff_t>(w) * cpuH, 0,
                        static_cast<size_t>(w) * gap * sizeof(uint32_t));

        Render::AreaChart(g_surface.Bits(), w, w, cpuH,
                          g_cpuHistory, g_settings.cpuColor, 255,
                          g_settings.cpuColor, fillA,
                          g_settings.cpuGradient, g_settings.smoothGraph, true);

        uint32_t* ramBuf = g_surface.Bits() + static_cast<ptrdiff_t>(w) * (cpuH + gap);
        ramGraph(ramBuf, w, ramH);

        label(g_surface.Bits(), w, cpuH, g_cpuHistory, L"CPU");
        label(ramBuf,           w, ramH, g_ramHistory, L"RAM");
    } else {
        // GetGraphWidths sized the surface as cpuW + gap + ramW, but the rect can
        // still have been clamped to the taskbar, so re-divide what we actually got.
        int gap = std::clamp(GetGraphGap(dpi), 0, std::max(0, w - 4));
        if (cpuW + gap + ramW > w) {
            cpuW = (w - gap) / 2;
            ramW = w - gap - cpuW;
        }
        if (cpuW <= 0 || ramW <= 0) {
            LOG_DBG("DrawSurface bail: w=%d gap=%d cpuW=%d ramW=%d",
                    w, gap, cpuW, ramW);
            return;
        }

        // Same reason as the stacked branch: wipe the gap columns so a shifted
        // gap cannot expose the previous frame's chart.
        for (int y = 0; gap > 0 && y < h; ++y)
            std::memset(g_surface.Bits() + static_cast<ptrdiff_t>(w) * y + cpuW, 0,
                        static_cast<size_t>(gap) * sizeof(uint32_t));

        Render::AreaChart(g_surface.Bits(), w, cpuW, h,
                          g_cpuHistory, g_settings.cpuColor, 255,
                          g_settings.cpuColor, fillA,
                          g_settings.cpuGradient, g_settings.smoothGraph, true);

        uint32_t* ramDst = g_surface.Bits() + cpuW + gap;
        ramGraph(ramDst, ramW, h);

        label(g_surface.Bits(), cpuW, h, g_cpuHistory, L"CPU");
        label(ramDst,           ramW, h, g_ramHistory, L"RAM");
    }
}

// ── Graph window ──────────────────────────────────────────────────────────────
// The graph is a layered child of Shell_TrayWnd rather than a topmost popup.
//
// A topmost popup cannot stay visible on Windows 11: while Start, Search or a
// shell flyout is open, Explorer moves Shell_TrayWnd into a higher z-order band
// (ZBID_IMMERSIVE_MOGO), and bands are composited above one another no matter
// what SetWindowPos says, so the taskbar painted straight over the graph. A
// child window lives in its parent's band and moves with it. Being a child also
// clips it to the taskbar and keeps it under anything that legitimately covers
// the taskbar - the Start menu, flyouts, fullscreen apps - with no topmost
// juggling or fullscreen heuristics of our own.
//
// It has to be WS_EX_LAYERED: the Windows 11 taskbar composites its XAML content
// above ordinary GDI-painted child windows, but a layered child is composited by
// DWM on top of it. Layered child windows need the Windows 8+ supportedOS entry
// in app.manifest.
//
// Returns true when g_graph exists and is parented to the current taskbar.
static bool EnsureGraphWindow(const TaskbarLayout& lay) noexcept {
    if (!lay.hTaskbar) return false;
    if (g_graph && ::IsWindow(g_graph) && ::GetParent(g_graph) == lay.hTaskbar)
        return true;

    if (g_graph && ::IsWindow(g_graph)) ::DestroyWindow(g_graph);
    g_graph      = nullptr;
    g_graphShown = false;

    // NOPARENTNOTIFY: creation must not SendMessage into Explorer, which would
    // block us for as long as Explorer is busy.
    HWND h = ::CreateWindowExW(
        WS_EX_LAYERED | WS_EX_NOPARENTNOTIFY | WS_EX_NOACTIVATE,
        kGraphClass, L"",
        WS_CHILD | WS_CLIPSIBLINGS,
        0, 0, 1, 1,
        lay.hTaskbar, nullptr, ::GetModuleHandleW(nullptr), nullptr);
    if (!h) {
        LOG_WARN("graph window creation failed (err %lu)", ::GetLastError());
        return false;
    }
    g_graph = h;
    LOG_INFO("graph window %p created in taskbar %p", (void*)h, (void*)lay.hTaskbar);
    return true;
}

// Explorer adds and re-orders its own children (XAML bridges, overflow hosts);
// keep the graph above its siblings. Only touches z-order when something is
// actually above us, so the steady state costs nothing and cannot flicker.
static void RaiseGraphAmongSiblings() noexcept {
    if (!g_graph || !::GetWindow(g_graph, GW_HWNDPREV)) return;
    ::SetWindowPos(g_graph, HWND_TOP, 0, 0, 0, 0,
                   SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE |
                   SWP_NOREDRAW | SWP_NOSENDCHANGING);
}

// Resize + redraw + push, as one atomic UpdateLayeredWindow. Never presents a
// surface that has not been drawn this pass, and never follows the present with
// a redundant SetWindowPos - either of those produced a visible blink.
static void UpdateGraph(const TaskbarLayout& lay) noexcept {
    if (g_drawSuppressed || !g_hwnd) {
        LOG_DBG("UpdateGraph skipped (suppressed=%d)", g_drawSuppressed ? 1 : 0);
        return;
    }

    RECT rc{};
    if (!ComputeGraphRect(lay, rc)) {
        LOG_DBG("UpdateGraph skipped: no rect (taskbar=%p tray=%p)",
                (void*)lay.hTaskbar, (void*)lay.hTrayNotify);
        return;
    }
    if (!EnsureGraphWindow(lay)) return;

    const int w = rc.right  - rc.left;
    const int h = rc.bottom - rc.top;
    const bool resized = (w != g_surface.Width() || h != g_surface.Height());
    if (!g_surface.Resize(w, h)) {
        LOG_DBG("UpdateGraph skipped: Resize(%d,%d) failed", w, h);
        return;
    }
    if (resized) LOG_DBG("surface resized to %dx%d", w, h);

    DrawSurface(lay.dpi > 0 ? lay.dpi : 96, UseStackedLayout(lay));

    // A child is positioned in its parent's client coordinates. Take the offset
    // from the same layout snapshot the rect came from, so the graph stays put
    // relative to the taskbar even while the taskbar itself is sliding (auto-hide).
    POINT clientOrg{ 0, 0 };
    RECT  tbWnd{};
    ::ClientToScreen(lay.hTaskbar, &clientOrg);
    ::GetWindowRect(lay.hTaskbar, &tbWnd);
    POINT pt{ rc.left - lay.rcTaskbar.left - (clientOrg.x - tbWnd.left),
              rc.top  - lay.rcTaskbar.top  - (clientOrg.y - tbWnd.top) };
    g_surface.Present(g_graph, pt);

    if (!g_graphShown) {
        // First reveal happens only once the surface holds real content.
        ::SetWindowPos(g_graph, HWND_TOP, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        g_graphShown = true;
    } else {
        RaiseGraphAmongSiblings();
    }
}

// ── Start-with-Windows registry key ──────────────────────────────────────────
// Writes (or clears) HKCU\...\Run\TaskbarGraphs. Always rewrites the value when
// enabled rather than assuming it is already correct: the stored command line
// goes stale as soon as the executable is moved or renamed, and the value can be
// missing entirely when the setting arrived from an ini file that was copied in.
static void ApplyAutostart(bool enable) noexcept {
    HKEY  hKey = nullptr;
    LSTATUS st = ::RegCreateKeyExW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
        0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, nullptr);
    if (st != ERROR_SUCCESS || !hKey) {
        LOG_WARN("autostart: cannot open Run key (err %ld)", st);
        return;
    }

    if (enable) {
        wchar_t exePath[MAX_PATH]{};
        if (!::GetModuleFileNameW(nullptr, exePath, MAX_PATH)) {
            LOG_WARN("autostart: GetModuleFileName failed (err %lu)", ::GetLastError());
            ::RegCloseKey(hKey);
            return;
        }
        wchar_t val[MAX_PATH + 16]{};
        swprintf_s(val, L"\"%s\" --startup", exePath);
        st = ::RegSetValueExW(hKey, L"TaskbarGraphs", 0, REG_SZ,
                              reinterpret_cast<const BYTE*>(val),
                              static_cast<DWORD>((wcslen(val) + 1) * sizeof(wchar_t)));
        if (st != ERROR_SUCCESS) LOG_WARN("autostart: write failed (err %ld)", st);
        else                     LOG_INFO("autostart: registered %ls", val);
    } else {
        st = ::RegDeleteValueW(hKey, L"TaskbarGraphs");
        if (st != ERROR_SUCCESS && st != ERROR_FILE_NOT_FOUND)
            LOG_WARN("autostart: delete failed (err %ld)", st);
    }
    ::RegCloseKey(hKey);
}

// ── Notification-area icon ────────────────────────────────────────────────────
// Always-available way to reach Settings and Exit, even when the graph cannot be
// attached to the taskbar. Lost whenever Explorer restarts, so it is re-added on
// TaskbarCreated, and retried from the safety timer if NIM_ADD failed (e.g. at
// logon, before the notification area exists).
static void AddTrayIcon(HWND hwnd) noexcept {
    if (g_trayAdded) return;
    if (!g_nid.cbSize) {
        g_nid.cbSize           = sizeof(g_nid);
        g_nid.hWnd             = hwnd;
        g_nid.uID              = kTrayIconId;
        g_nid.uFlags           = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
        g_nid.uCallbackMessage = kMsgTray;
        if (FAILED(::LoadIconMetric(::GetModuleHandleW(nullptr),
                                    MAKEINTRESOURCEW(IDI_APPICON), LIM_SMALL,
                                    &g_nid.hIcon)))
            g_nid.hIcon = ::LoadIconW(nullptr, IDI_APPLICATION);
        if (!::LoadStringW(::GetModuleHandleW(nullptr), IDS_TRAY_TOOLTIP,
                           g_nid.szTip, ARRAYSIZE(g_nid.szTip)))
            wcscpy_s(g_nid.szTip, L"TaskbarGraphs");
    }
    if (!::Shell_NotifyIconW(NIM_ADD, &g_nid)) {
        LOG_DBG("tray icon: NIM_ADD failed");
        return;
    }
    g_nid.uVersion = NOTIFYICON_VERSION_4;
    ::Shell_NotifyIconW(NIM_SETVERSION, &g_nid);
    g_trayAdded = true;
    LOG_INFO("tray icon added");
}

static void RemoveTrayIcon() noexcept {
    if (g_trayAdded) ::Shell_NotifyIconW(NIM_DELETE, &g_nid);
    g_trayAdded = false;
    // Stock icons must not be destroyed; DestroyIcon on one just fails.
    if (g_nid.hIcon) ::DestroyIcon(g_nid.hIcon);
    g_nid.hIcon = nullptr;
}

// ── Resize all history buffers ────────────────────────────────────────────────
// History::Resize is a no-op when the capacity is unchanged and preserves the
// samples otherwise, so re-applying settings no longer wipes the graph.
// One sample is pushed per tick, so the capacity that spans the configured
// duration depends on the interval too: 60 s at 250 ms is 240 samples.
static void ResizeHistories() noexcept {
    const int intervalMs = std::max(1, g_settings.updateIntervalMs);
    const int samples    = std::max(2,
        (g_settings.historySeconds * 1000 + intervalMs - 1) / intervalMs);
    g_cpuHistory.Resize(samples);
    g_ramHistory.Resize(samples);
    g_pagesReadRaw.Resize(samples);
    g_pagesWrittenRaw.Resize(samples);
    g_pagesReadHistory.Resize(samples);
    g_pagesWrittenHistory.Resize(samples);
}

// ── Apply live settings (timer + history size + reposition) ──────────────────
static void ApplySettingsLive(HWND hwnd, const Settings& prev) noexcept {
    SettingsIO::Save(g_settings);
    if (prev.startWithWindows != g_settings.startWithWindows)
        ApplyAutostart(g_settings.startWithWindows);
    ResizeHistories();
    if (prev.updateIntervalMs != g_settings.updateIntervalMs) {
        ::KillTimer(hwnd, kTimerSample);
        ::SetCoalescableTimer(hwnd, kTimerSample,
                              static_cast<UINT>(g_settings.updateIntervalMs), nullptr, 0);
    }
    ::PostMessageW(hwnd, WM_USER + 1, 0, 0);
}

// ── Settings dialog ───────────────────────────────────────────────────────────
static bool g_settingsOpen = false;

static void OpenSettings(HWND hwnd) noexcept {
    if (g_settingsOpen) return;          // WM_COPYDATA can arrive while modal
    g_settingsOpen = true;

    const Settings backup  = g_settings;
    g_settingsBeforeDialog = backup;

    // The graph keeps updating behind the dialog; only the popup menu needs
    // draw suppression.
    const bool ok = ShowSettingsDialog(hwnd, g_settings);
    g_settingsOpen = false;

    // g_settingsBeforeDialog tracks what is actually live right now: the state
    // before the dialog opened, advanced by every Apply. Diff against that, not
    // against `backup`, or OK after Apply misses changes that were reverted in
    // the dialog (e.g. 1s -> Apply 250ms -> back to 1s -> OK left the timer at
    // 250ms).
    if (!ok) g_settings = backup;        // roll back anything Apply made live
    ApplySettingsLive(hwnd, g_settingsBeforeDialog);
    g_settingsBeforeDialog = g_settings;
}

// ── Context menu ──────────────────────────────────────────────────────────────
static void ShowContextMenu(HWND hwnd) noexcept {
    HMENU hMenu = ::CreatePopupMenu();
    if (!hMenu) return;

    // Escaped ellipsis, not a literal one: these sources are UTF-8 without a BOM, so
    // MSVC decodes literals with the system ANSI codepage unless /utf-8 is set.
    ::AppendMenuW(hMenu, MF_STRING, IDM_SETTINGS, L"&Settings\u2026");
    ::AppendMenuW(hMenu, MF_STRING, IDM_PAUSE,
                  g_paused ? L"&Resume" : L"&Pause");
    ::AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(hMenu, MF_STRING |
                  (g_settings.stackedLayout ? MF_CHECKED : 0),
                  IDM_LAYOUT, L"Stacked &Layout");
    ::AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(hMenu, MF_STRING, IDM_ABOUT, L"&About");
    ::AppendMenuW(hMenu, MF_STRING, IDM_EXIT,  L"E&xit");

    POINT pt;
    ::GetCursorPos(&pt);
    ::SetForegroundWindow(hwnd);

    g_drawSuppressed = true;
    int cmd = ::TrackPopupMenuEx(hMenu,
                  TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                  pt.x, pt.y, hwnd, nullptr);
    g_drawSuppressed = false;

    ::PostMessageW(hwnd, WM_NULL, 0, 0);
    ::DestroyMenu(hMenu);

    switch (cmd) {
    case IDM_SETTINGS:
        OpenSettings(hwnd);
        break;
    case IDM_PAUSE:
        g_paused = !g_paused;
        break;
    case IDM_LAYOUT:
        g_settings.stackedLayout = !g_settings.stackedLayout;
        SettingsIO::Save(g_settings);
        ::PostMessageW(hwnd, WM_USER + 1, 0, 0);
        break;
    case IDM_ABOUT:
        ::MessageBoxW(hwnd,
            L"TaskbarGraphs " TG_VERSION_WSTRING
#if TG_VERSION_MAJOR == 0
            L" (pre-release)"
#endif
            L"\n"
            L"Real-time CPU & RAM graphs on your taskbar.\n\n"
            L"Right-click for options.",
            L"About TaskbarGraphs", MB_OK | MB_ICONINFORMATION);
        break;
    case IDM_EXIT:
        ::DestroyWindow(hwnd);   // let WM_DESTROY run its cleanup
        break;
    }
}

// ── Graph window procedure ────────────────────────────────────────────────────
// Input only. Everything that must outlive an Explorer restart lives on the host.
static LRESULT CALLBACK GraphWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;            // never steal activation from the taskbar

    case WM_LBUTTONDBLCLK:
        if (g_hwnd) ::PostMessageW(g_hwnd, WM_USER + 3, 0, 0);
        return 0;

    case WM_RBUTTONUP:
        if (g_hwnd) ShowContextMenu(g_hwnd);
        return 0;

    case WM_DESTROY:
        // Also reached when Explorer exits and takes its children with it; the
        // next UpdateGraph recreates us in the new taskbar.
        if (hwnd == g_graph) { g_graph = nullptr; g_graphShown = false; }
        return 0;
    }
    return ::DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ── Host window procedure ─────────────────────────────────────────────────────
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == s_taskbarCreated) {
        g_tracker.Attach(hwnd);          // Attach re-probes and re-hooks safely
        UpdateGraph(g_tracker.GetLayout());   // recreates the graph in the new taskbar
        g_trayAdded = false;             // the new Explorer has no icon of ours
        AddTrayIcon(hwnd);
        return 0;
    }
    if (msg == s_settingsChanged) {
        SettingsIO::Load(g_settings);
        ResizeHistories();
        ::PostMessageW(hwnd, WM_USER + 1, 0, 0);
        return 0;
    }

    switch (msg) {
    case WM_USER + 1:
        UpdateGraph(g_tracker.GetLayout());
        return 0;

    case WM_USER + 2:
        // Settings were live-applied via the Apply button.
        ApplySettingsLive(hwnd, g_settingsBeforeDialog);
        g_settingsBeforeDialog = g_settings;
        return 0;

    case WM_COPYDATA: {
        auto* cds = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
        if (cds && cds->dwData == 1) {
            // Another instance was launched with --settings. Post rather than
            // open here so the sender's SendMessage is not blocked by our modal
            // dialog.
            ::PostMessageW(hwnd, WM_USER + 3, 0, 0);
        }
        return TRUE;
    }

    case WM_USER + 3:
        OpenSettings(hwnd);
        return 0;

    case kMsgTray:
        // NOTIFYICON_VERSION_4: the event is in LOWORD(lParam).
        switch (LOWORD(lParam)) {
        case WM_CONTEXTMENU:
            ShowContextMenu(hwnd);
            break;
        case WM_LBUTTONDBLCLK:
        case NIN_KEYSELECT:
            // Post, like the graph's double-click, so the dialog's modal loop
            // does not run nested inside the shell's callback.
            ::PostMessageW(hwnd, WM_USER + 3, 0, 0);
            break;
        }
        return 0;

    case WM_TIMER:
        if (wParam == kTimerSample) {
            if (g_paused) return 0;

            SystemMetrics m = Metrics::Sample();
            g_cpuHistory.Push(m.cpu);
            g_ramHistory.Push(m.ram);
            g_pagesReadRaw.Push(m.pagesReadPerSec);
            g_pagesWrittenRaw.Push(m.pagesWrittenPerSec);

            UpdateGraph(g_tracker.GetLayout());
        } else if (wParam == kTimerSafety) {
            // Backstop for layout changes the WinEvent hook misses, and for an
            // Explorer restart whose TaskbarCreated broadcast we did not see:
            // Reprobe picks up the new Shell_TrayWnd and the resulting
            // UpdateGraph re-creates the graph inside it.
            g_tracker.Reprobe();
            if (!g_trayAdded) AddTrayIcon(hwnd);
        }
        return 0;

    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
        g_tracker.Reprobe();
        UpdateGraph(g_tracker.GetLayout());
        return 0;

    case WM_WTSSESSION_CHANGE:
        if (wParam == WTS_SESSION_LOCK   && g_settings.pauseWhenLocked) g_paused = true;
        if (wParam == WTS_SESSION_UNLOCK && g_settings.pauseWhenLocked) g_paused = false;
        return 0;

    case WM_DESTROY:
        ::KillTimer(hwnd, kTimerSample);
        ::KillTimer(hwnd, kTimerSafety);
        if (g_graph && ::IsWindow(g_graph)) ::DestroyWindow(g_graph);
        g_graph = nullptr;
        g_tracker.Detach();
        RemoveTrayIcon();
        ::PostQuitMessage(0);
        return 0;
    }
    return ::DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ── Entry point ───────────────────────────────────────────────────────────────
int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR lpCmdLine, int) {
    EnableDpiAwareness();

    HANDLE hMutex = ::CreateMutexW(nullptr, TRUE, kMutexName);
    if (::GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND hExisting = ::FindWindowW(kWndClass, nullptr);
        if (hExisting && lpCmdLine && wcsstr(lpCmdLine, L"--settings")) {
            COPYDATASTRUCT cds{ 1,
                static_cast<DWORD>((wcslen(lpCmdLine) + 1) * sizeof(wchar_t)),
                static_cast<void*>(lpCmdLine) };
            // Time-bounded so we cannot hang if the other instance is busy.
            DWORD_PTR res = 0;
            ::SendMessageTimeoutW(hExisting, WM_COPYDATA, 0,
                                  reinterpret_cast<LPARAM>(&cds),
                                  SMTO_ABORTIFHUNG, 2000, &res);
        }
        if (hMutex) ::CloseHandle(hMutex);
        return 0;
    }

    INITCOMMONCONTROLSEX icex{ sizeof(icex), ICC_WIN95_CLASSES | ICC_STANDARD_CLASSES };
    ::InitCommonControlsEx(&icex);

    SettingsIO::Load(g_settings);
    {
        // stderr is discarded in a WIN32 GUI process, so the log has to go to a
        // file to be worth anything. Sits next to the ini.
        wchar_t logPath[MAX_PATH]{};
        wcscpy_s(logPath, SettingsIO::IniPath());
        if (wchar_t* dot = wcsrchr(logPath, L'.')) wcscpy_s(dot, 5, L".log");
        Log::Init(static_cast<LogLevel>(g_settings.logLevel), logPath);
    }
    Metrics::Init();
    ResizeHistories();
    g_settingsBeforeDialog = g_settings;

    // The Run value is only written when the checkbox is toggled, so it drifts
    // out of sync when the exe moves or when the ini already had the setting on.
    // Reconcile it against the loaded setting on every launch.
    ApplyAutostart(g_settings.startWithWindows);

    s_taskbarCreated  = ::RegisterWindowMessageW(L"TaskbarCreated");
    s_settingsChanged = ::RegisterWindowMessageW(L"TaskbarGraphs.SettingsChanged");

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.hInstance  = hInstance;
    wc.lpfnWndProc= WndProc;
    wc.lpszClassName = kWndClass;
    wc.hCursor    = ::LoadCursorW(nullptr, IDC_ARROW);
    ::RegisterClassExW(&wc);

    WNDCLASSEXW gwc{ sizeof(gwc) };
    gwc.hInstance     = hInstance;
    gwc.lpfnWndProc   = GraphWndProc;
    gwc.lpszClassName = kGraphClass;
    gwc.hCursor       = ::LoadCursorW(nullptr, IDC_ARROW);
    gwc.style         = CS_DBLCLKS;   // without this WM_LBUTTONDBLCLK never arrives
    ::RegisterClassExW(&gwc);

    // Hidden host: never shown. A real top-level window rather than a
    // message-only one, because message-only windows miss the TaskbarCreated
    // broadcast and cannot be found by FindWindow for the --settings IPC.
    g_hwnd = ::CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kWndClass, L"",
        WS_POPUP,
        0, 0, 1, 1,
        nullptr, nullptr, hInstance, nullptr);
    if (!g_hwnd) return 1;

    g_tracker.Attach(g_hwnd);
    UpdateGraph(g_tracker.GetLayout());
    AddTrayIcon(g_hwnd);

    ::WTSRegisterSessionNotification(g_hwnd, NOTIFY_FOR_THIS_SESSION);

    ::SetCoalescableTimer(g_hwnd, kTimerSample,
                          static_cast<UINT>(g_settings.updateIntervalMs), nullptr, 0);
    ::SetCoalescableTimer(g_hwnd, kTimerSafety, kSafetyMs, nullptr, 0);

    MSG msg{};
    while (::GetMessageW(&msg, nullptr, 0, 0) > 0) {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }

    ::WTSUnRegisterSessionNotification(g_hwnd);
    if (hMutex) ::CloseHandle(hMutex);
    Log::Flush();
    return static_cast<int>(msg.wParam);
}
