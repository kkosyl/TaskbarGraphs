#include "TaskbarTracker.h"
#include "core/Log.h"
#include <shellapi.h>
#include <cstdlib>

TaskbarTracker* TaskbarTracker::s_instance = nullptr;

static bool SameGeometry(const TaskbarLayout& a, const TaskbarLayout& b) noexcept {
    return a.hTaskbar    == b.hTaskbar
        && a.hTrayNotify == b.hTrayNotify
        && a.edge        == b.edge
        && a.dpi         == b.dpi
        && ::EqualRect(&a.rcTaskbar,    &b.rcTaskbar)
        && ::EqualRect(&a.rcTrayNotify, &b.rcTrayNotify);
}

bool TaskbarTracker::Attach(HWND msgWnd) noexcept {
    // Attach is called again after every Explorer restart; releasing the old
    // hook first stops us leaking one (and double-handling every event) each time.
    if (hook_) { ::UnhookWinEvent(hook_); hook_ = nullptr; }

    s_instance = this;
    msgWnd_    = msgWnd;
    Reprobe();

    HWND hTaskbar = GetLayout().hTaskbar;
    if (!hTaskbar) {
        LOG_WARN("TaskbarTracker: Shell_TrayWnd not found");
        return false;
    }

    DWORD pid = 0;
    DWORD tid = ::GetWindowThreadProcessId(hTaskbar, &pid);

    hook_ = ::SetWinEventHook(
        EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE,
        nullptr,
        &TaskbarTracker::WinEventProc,
        pid, tid,
        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);

    if (!hook_) {
        LOG_WARN("TaskbarTracker: SetWinEventHook failed (err %lu)", ::GetLastError());
        return false;
    }
    return true;
}

void TaskbarTracker::Detach() noexcept {
    if (hook_) { ::UnhookWinEvent(hook_); hook_ = nullptr; }
    msgWnd_    = nullptr;
    s_instance = nullptr;
}

void TaskbarTracker::Reprobe() noexcept {
    HWND hTaskbar = ::FindWindowW(L"Shell_TrayWnd", nullptr);
    HWND hTray    = hTaskbar
        ? ::FindWindowExW(hTaskbar, nullptr, L"TrayNotifyWnd", nullptr)
        : nullptr;

    ::AcquireSRWLockExclusive(&srw_);
    layout_.hTaskbar    = hTaskbar;
    layout_.hTrayNotify = hTray;
    ::ReleaseSRWLockExclusive(&srw_);

    RefreshLayout(/*force=*/true);
}

void TaskbarTracker::RefreshLayout(bool force) noexcept {
    TaskbarLayout l{};
    TaskbarLayout prev{};

    ::AcquireSRWLockShared(&srw_);
    prev          = layout_;
    l.hTaskbar    = layout_.hTaskbar;
    l.hTrayNotify = layout_.hTrayNotify;
    ::ReleaseSRWLockShared(&srw_);

    if (!l.hTaskbar) return;

    // Everything below is a local, non-blocking query. Nothing here may
    // SendMessage into Explorer: this runs on every LOCATIONCHANGE burst, and a
    // cross-process call would stall our message loop for as long as Explorer is
    // busy - which is exactly what froze the graph while windows were minimising.
    RECT rc{};
    if (!::GetWindowRect(l.hTaskbar, &rc)) return;
    l.rcTaskbar = rc;

    if (l.hTrayNotify)
        ::GetWindowRect(l.hTrayNotify, &l.rcTrayNotify);

    // Determine edge from taskbar geometry
    HMONITOR hMon = ::MonitorFromWindow(l.hTaskbar, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{ sizeof(mi) };
    if (hMon && ::GetMonitorInfoW(hMon, &mi)) {
        int tw = rc.right  - rc.left;
        int th = rc.bottom - rc.top;
        bool wide = tw > th;
        if (wide)
            l.edge = rc.top < mi.rcMonitor.top + 10 ? TaskbarEdge::Top : TaskbarEdge::Bottom;
        else
            l.edge = rc.left < mi.rcMonitor.left + 10 ? TaskbarEdge::Left : TaskbarEdge::Right;
    }

    // DPI of the taskbar's monitor. Read on every refresh rather than cached per
    // HMONITOR: changing a monitor's scale factor keeps its HMONITOR, so a cache
    // keyed on it never saw the new DPI. GetDpiForMonitor is a cheap local query.
    // shcore is loaded explicitly (from System32) so the lookup cannot depend on
    // some other DLL having pulled it in first.
    if (hMon) {
        using FnGetDpi = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
        static const auto pfn = [] {
            HMODULE shcore = ::LoadLibraryExW(L"shcore.dll", nullptr,
                                              LOAD_LIBRARY_SEARCH_SYSTEM32);
            return shcore ? reinterpret_cast<FnGetDpi>(
                                ::GetProcAddress(shcore, "GetDpiForMonitor"))
                          : nullptr;
        }();
        UINT dpiX = 96, dpiY = 96;
        if (pfn && SUCCEEDED(pfn(hMon, 0 /*MDT_EFFECTIVE_DPI*/, &dpiX, &dpiY)))
            l.dpi = static_cast<int>(dpiX);
    }

    const bool changed = !SameGeometry(prev, l);
    if (changed) {
        ::AcquireSRWLockExclusive(&srw_);
        layout_ = l;
        ::ReleaseSRWLockExclusive(&srw_);
    }
    if (!changed && !force) return;

    // Rate limit repaints; a forced refresh always gets through.
    const ULONGLONG now = ::GetTickCount64();
    if (!force && now - lastNotify_ < kMinNotifyMs) return;
    lastNotify_ = now;

    if (msgWnd_)
        ::PostMessageW(msgWnd_, WM_USER + 1, 0, 0);
}

TaskbarLayout TaskbarTracker::GetLayout() const noexcept {
    ::AcquireSRWLockShared(&srw_);
    TaskbarLayout l = layout_;
    ::ReleaseSRWLockShared(&srw_);
    return l;
}

void CALLBACK TaskbarTracker::WinEventProc(
    HWINEVENTHOOK, DWORD, HWND hwnd,
    LONG idObject, LONG, DWORD, DWORD) noexcept
{
    if (!s_instance) return;
    if (idObject != OBJID_WINDOW) return;   // ignore per-child-element churn

    // Only care about location changes on Shell_TrayWnd or TrayNotifyWnd.
    TaskbarLayout cur = s_instance->GetLayout();
    if (hwnd == cur.hTaskbar || hwnd == cur.hTrayNotify)
        s_instance->RefreshLayout(/*force=*/false);
}
