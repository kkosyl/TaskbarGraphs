#include "LayeredWindow.h"

bool LayeredWindow::Resize(int w, int h) noexcept {
    if (w == w_ && h == h_ && bits_) return true;
    Release();
    if (w <= 0 || h <= 0) return false;

    HDC hdcScreen = ::GetDC(nullptr);
    hdcMem_ = ::CreateCompatibleDC(hdcScreen);
    ::ReleaseDC(nullptr, hdcScreen);
    if (!hdcMem_) return false;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = w;
    bmi.bmiHeader.biHeight      = -h; // top-down
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* pv = nullptr;
    hBmp_ = ::CreateDIBSection(hdcMem_, &bmi, DIB_RGB_COLORS, &pv, nullptr, 0);
    if (!hBmp_) { Release(); return false; }

    bits_   = static_cast<uint32_t*>(pv);
    hOldBmp_ = static_cast<HBITMAP>(::SelectObject(hdcMem_, hBmp_));
    w_ = w;
    h_ = h;
    return true;
}

void LayeredWindow::Present(HWND hwnd, POINT pt) noexcept {
    if (!hwnd || !hdcMem_ || !bits_) return;

    HDC hdcScreen = ::GetDC(nullptr);
    if (!hdcScreen) return;

    POINT ptSrc{0, 0};
    SIZE  sz{w_, h_};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};

    ::UpdateLayeredWindow(hwnd, hdcScreen, &pt, &sz,
                          hdcMem_, &ptSrc, 0, &blend, ULW_ALPHA);
    ::ReleaseDC(nullptr, hdcScreen);
}

void LayeredWindow::Release() noexcept {
    if (hdcMem_) {
        if (hOldBmp_) ::SelectObject(hdcMem_, hOldBmp_);
        ::DeleteDC(hdcMem_);
        hdcMem_ = nullptr;
    }
    if (hBmp_) { ::DeleteObject(hBmp_); hBmp_ = nullptr; }
    hOldBmp_ = nullptr;
    bits_ = nullptr;
    w_ = h_ = 0;
}
