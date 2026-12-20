#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>

// Manages a single off-screen DIB section used as the compositing surface,
// and submits it to DWM via UpdateLayeredWindow in one atomic call.
class LayeredWindow {
public:
    LayeredWindow() = default;
    ~LayeredWindow() { Release(); }

    LayeredWindow(const LayeredWindow&) = delete;
    LayeredWindow& operator=(const LayeredWindow&) = delete;

    // Create or recreate the DIB. Returns false on allocation failure.
    bool Resize(int w, int h) noexcept;

    // Raw pixel buffer (premultiplied BGRA). Valid after Resize succeeds.
    [[nodiscard]] uint32_t* Bits() noexcept { return bits_; }
    [[nodiscard]] int Width()  const noexcept { return w_; }
    [[nodiscard]] int Height() const noexcept { return h_; }

    // Push the current pixel buffer to hwnd at position pt: screen coordinates
    // for a top-level window, parent client coordinates for a child window.
    // hwnd must be a WS_EX_LAYERED window.
    void Present(HWND hwnd, POINT pt) noexcept;

private:
    void Release() noexcept;

    HDC      hdcMem_  = nullptr;
    HBITMAP  hBmp_    = nullptr;
    HBITMAP  hOldBmp_ = nullptr;
    uint32_t* bits_   = nullptr;
    int       w_ = 0, h_ = 0;
};
