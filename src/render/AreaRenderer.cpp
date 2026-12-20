#include "AreaRenderer.h"
#include "core/Theme.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstring>
#include <cwchar>
#include <algorithm>

void Render::ClearHittable(uint32_t* dst, int stride, int w, int h) noexcept {
    constexpr uint32_t kHittable = 0x01000000u;
    for (int row = 0; row < h; ++row)
        for (int col = 0; col < w; ++col)
            dst[row * stride + col] = kHittable;
}

// Premultiplied source-over: d = s + d * (1 - sA), per channel including alpha.
static inline uint32_t BlendOver(uint32_t d, uint32_t s) noexcept {
    const uint32_t inv = 255u - (s >> 24);
    if (inv == 0) return s;
    uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        uint32_t sc = (s >> shift) & 0xFFu;
        uint32_t dc = (d >> shift) & 0xFFu;
        uint32_t c  = sc + (dc * inv + 127u) / 255u;
        out |= (c > 255u ? 255u : c) << shift;
    }
    return out;
}

void Render::AreaChart(uint32_t* dst, int stride, int w, int h,
                       const History& hist,
                       uint32_t lineArgb, uint8_t lineAlpha,
                       uint32_t fillArgb, uint8_t fillAlpha,
                       bool gradientEnabled,
                       bool smoothEnabled,
                       bool clearFirst,
                       bool blendOver) noexcept
{
    if (!dst || w <= 0 || h <= 0) return;

    auto put = [&](int idx, uint32_t premul) {
        dst[idx] = blendOver ? BlendOver(dst[idx], premul) : premul;
    };

    if (clearFirst)
        ClearHittable(dst, stride, w, h);

    if (hist.Count() == 0) return;

    // Gradient bands are derived from the fill color (bottom-dark to top-bright)
    static const float kGradFactors[4] = { 0.65f, 0.80f, 0.95f, 1.05f };

    uint32_t premulBands[4]{};
    const uint32_t fillPremul = Theme::PremulArgb(fillArgb, fillAlpha);
    const uint32_t linePremul = Theme::PremulArgb(lineArgb, lineAlpha);
    if (gradientEnabled) {
        for (int i = 0; i < 4; ++i) {
            float f = kGradFactors[i];
            uint8_t r = static_cast<uint8_t>(std::min(255.f, static_cast<float>((fillArgb >> 16) & 0xFF) * f));
            uint8_t g = static_cast<uint8_t>(std::min(255.f, static_cast<float>((fillArgb >>  8) & 0xFF) * f));
            uint8_t b = static_cast<uint8_t>(std::min(255.f, static_cast<float>( fillArgb        & 0xFF) * f));
            premulBands[i] = Theme::PremulArgb((static_cast<uint32_t>(r) << 16) |
                                               (static_cast<uint32_t>(g) <<  8) |
                                                static_cast<uint32_t>(b), fillAlpha);
        }
    }

    // Precompute fixed-point heights (8 fractional bits) for all columns
    constexpr int kMaxW = 2048;
    const int safeW = w < kMaxW ? w : kMaxW;
    int rawFH[kMaxW];
    for (int x = 0; x < safeW; ++x) {
        uint8_t peak = hist.ColumnPeak(x, w);
        rawFH[x] = (static_cast<int>(peak) * (h << 8)) / 255;
    }

    // Apply 5-tap Gaussian blur [1,4,6,4,1]/16 to column heights
    int smoothFH[kMaxW];
    if (smoothEnabled && safeW > 1) {
        for (int x = 0; x < safeW; ++x) {
            int a = rawFH[x < 2          ? 0        : x - 2];
            int b = rawFH[x < 1          ? 0        : x - 1];
            int c = rawFH[x];
            int d = rawFH[x + 1 >= safeW ? safeW-1  : x + 1];
            int e = rawFH[x + 2 >= safeW ? safeW-1  : x + 2];
            smoothFH[x] = (a + 4*b + 6*c + 4*d + e) / 16;
        }
    }
    const int* colFH = (smoothEnabled && safeW > 1) ? smoothFH : rawFH;

    for (int x = 0; x < w; ++x) {
        int fixedH     = colFH[x < safeW ? x : safeW - 1];
        int fullPixels = fixedH >> 8;
        int frac       = fixedH & 0xFF;

        // With no fractional row, the line pixel replaces the topmost fill row.
        // Overwriting makes that free; blending must skip the row, or it would
        // composite fill and then line onto the same pixel.
        const bool lineOnFillTop = !(fullPixels < h && frac > 0) &&
                                   fullPixels > 0 && fullPixels <= h;
        const int  fillRows = (blendOver && lineOnFillTop) ? fullPixels - 1 : fullPixels;

        for (int y = 0; y < fillRows && y < h; ++y) {
            uint32_t col;
            if (gradientEnabled) {
                int band = std::min(3, (y * 4) / h);
                col = premulBands[band];
            } else {
                col = fillPremul;
            }
            put((h - 1 - y) * stride + x, col);
        }

        if (fullPixels < h && frac > 0) {
            uint8_t a = static_cast<uint8_t>((static_cast<int>(lineAlpha) * frac) >> 8);
            uint32_t topColor = lineArgb;
            if (gradientEnabled) {
                float f = kGradFactors[std::min(3, (fullPixels * 4) / h)];
                uint8_t r = static_cast<uint8_t>(std::min(255.f, static_cast<float>((fillArgb >> 16) & 0xFF) * f));
                uint8_t g = static_cast<uint8_t>(std::min(255.f, static_cast<float>((fillArgb >>  8) & 0xFF) * f));
                uint8_t b = static_cast<uint8_t>(std::min(255.f, static_cast<float>( fillArgb        & 0xFF) * f));
                topColor = (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
            }
            put((h - 1 - fullPixels) * stride + x, Theme::PremulArgb(topColor, a));
        } else if (lineOnFillTop) {
            put((h - fullPixels) * stride + x, linePremul);
        }
    }
}

void Render::RenderLabel(uint32_t* dst, int stride, int w, int h,
                         const wchar_t* text, uint32_t color, int fontSizePt,
                         int posEnum) noexcept
{
    if (!dst || !text || *text == L'\0' || w <= 0 || h <= 0) return;

    HDC hdcTemp = ::CreateCompatibleDC(nullptr);
    if (!hdcTemp) return;

    int fontHeightPx = -::MulDiv(fontSizePt, 96, 72);
    HFONT hFont = ::CreateFontW(
        fontHeightPx, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    if (!hFont) { ::DeleteDC(hdcTemp); return; }

    HFONT hOldFont = static_cast<HFONT>(::SelectObject(hdcTemp, hFont));

    int len = static_cast<int>(::wcslen(text));
    SIZE textSz{};
    ::GetTextExtentPoint32W(hdcTemp, text, len, &textSz);
    int tw = textSz.cx + 4;
    int th = textSz.cy + 2;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = tw;
    bmi.bmiHeader.biHeight      = -th;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* pBits = nullptr;
    HBITMAP hBmp = ::CreateDIBSection(hdcTemp, &bmi, DIB_RGB_COLORS, &pBits, nullptr, 0);
    if (!hBmp) {
        ::SelectObject(hdcTemp, hOldFont);
        ::DeleteObject(hFont);
        ::DeleteDC(hdcTemp);
        return;
    }

    HBITMAP hOldBmp = static_cast<HBITMAP>(::SelectObject(hdcTemp, hBmp));

    RECT rc{ 0, 0, tw, th };
    ::FillRect(hdcTemp, &rc, static_cast<HBRUSH>(::GetStockObject(WHITE_BRUSH)));
    ::SetBkMode(hdcTemp, TRANSPARENT);
    ::SetTextColor(hdcTemp, RGB(0, 0, 0));
    ::TextOutW(hdcTemp, 2, 1, text, len);
    ::GdiFlush();

    int lx, ly;
    switch (posEnum) {
    case 1:  lx = w - tw - 3; ly = 3;           break;
    case 2:  lx = 3;          ly = h - th - 3;   break;
    case 3:  lx = w - tw - 3; ly = h - th - 3;   break;
    default: lx = 3;          ly = 3;             break;
    }

    uint8_t cr = static_cast<uint8_t>((color >> 16) & 0xFF);
    uint8_t cg = static_cast<uint8_t>((color >>  8) & 0xFF);
    uint8_t cb = static_cast<uint8_t>( color        & 0xFF);

    auto* src = static_cast<uint32_t*>(pBits);
    for (int row = 0; row < th; ++row) {
        int dstRow = ly + row;
        if (dstRow < 0 || dstRow >= h) continue;
        for (int col = 0; col < tw; ++col) {
            int dstCol = lx + col;
            if (dstCol < 0 || dstCol >= w) continue;

            uint32_t px = src[row * tw + col];
            uint8_t lum = static_cast<uint8_t>(
                (((px >> 16) & 0xFF) * 77u +
                 ((px >>  8) & 0xFF) * 150u +
                 ( px        & 0xFF) * 29u) >> 8);
            uint8_t a = 255 - lum;
            if (a < 12) continue;

            uint32_t pr = (static_cast<uint32_t>(cr) * a) / 255u;
            uint32_t pg = (static_cast<uint32_t>(cg) * a) / 255u;
            uint32_t pb = (static_cast<uint32_t>(cb) * a) / 255u;
            dst[dstRow * stride + dstCol] =
                (static_cast<uint32_t>(a) << 24) | (pr << 16) | (pg << 8) | pb;
        }
    }

    ::SelectObject(hdcTemp, hOldBmp);
    ::SelectObject(hdcTemp, hOldFont);
    ::DeleteObject(hBmp);
    ::DeleteObject(hFont);
    ::DeleteDC(hdcTemp);
}
