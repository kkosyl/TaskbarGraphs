#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

enum class TaskbarEdge { Bottom, Top, Left, Right };

struct TaskbarLayout {
    HWND        hTaskbar    = nullptr;
    HWND        hTrayNotify = nullptr;
    RECT        rcTaskbar{};
    RECT        rcTrayNotify{};
    TaskbarEdge edge        = TaskbarEdge::Bottom;
    int         dpi         = 96;
};

// Tracks Shell_TrayWnd position in real time using WinEventHook + polling timer.
// Call GetLayout() to get the latest snapshot.
class TaskbarTracker {
public:
    TaskbarTracker() = default;
    ~TaskbarTracker() { Detach(); }

    TaskbarTracker(const TaskbarTracker&) = delete;
    TaskbarTracker& operator=(const TaskbarTracker&) = delete;

    // Attach hooks. msgWnd receives WM_USER+1 whenever the layout changes.
    // Safe to call again (e.g. after a TaskbarCreated broadcast): the previous
    // hook is released first.
    bool Attach(HWND msgWnd) noexcept;
    void Detach() noexcept;

    // Returns the most recently calculated layout.
    [[nodiscard]] TaskbarLayout GetLayout() const noexcept;

    // Re-probe Shell_TrayWnd (call after a TaskbarCreated broadcast).
    void Reprobe() noexcept;

    // WinEventProc — must be public for the static callback trampoline.
    static void CALLBACK WinEventProc(HWINEVENTHOOK, DWORD, HWND,
                                      LONG, LONG, DWORD, DWORD) noexcept;

private:
    // force: notify the message window even if nothing appears to have changed.
    void RefreshLayout(bool force) noexcept;

    static TaskbarTracker* s_instance;

    HWND              msgWnd_   = nullptr;
    HWINEVENTHOOK     hook_     = nullptr;
    mutable SRWLOCK   srw_      = SRWLOCK_INIT;
    TaskbarLayout     layout_;

    // EVENT_OBJECT_LOCATIONCHANGE arrives in bursts (window minimise/restore
    // animations retag every taskbar button). Rate limit the notifications so a
    // burst cannot turn into a repaint storm.
    ULONGLONG         lastNotify_  = 0;
    static constexpr ULONGLONG kMinNotifyMs = 50;
};
