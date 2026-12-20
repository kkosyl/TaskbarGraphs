#pragma once
#include <cstdint>
#include "core/History.h"

namespace Render {

// Fill a sub-region of dst with the "invisible but hittable" sentinel.
// stride: row pitch of dst in uint32_t elements (may exceed w for sub-regions).
void ClearHittable(uint32_t* dst, int stride, int w, int h) noexcept;

// gradColors parameter removed; gradient is auto-derived from fillArgb when gradientEnabled.
// blendOver: composite each pixel source-over onto what is already in dst instead
// of overwriting it, so a translucent series lets the one beneath show through.
void AreaChart(uint32_t* dst, int stride, int w, int h,
               const History& hist,
               uint32_t lineArgb, uint8_t lineAlpha,
               uint32_t fillArgb, uint8_t fillAlpha,
               bool gradientEnabled = false,
               bool smoothEnabled   = false,
               bool clearFirst      = true,
               bool blendOver       = false) noexcept;

// Render a GDI text label into a premultiplied BGRA sub-region.
//   color: 0x00RRGGBB; fontSizePt: approximate point size.
//   posEnum: 0=top-left, 1=top-right, 2=bottom-left, 3=bottom-right.
void RenderLabel(uint32_t* dst, int stride, int w, int h,
                 const wchar_t* text, uint32_t color, int fontSizePt,
                 int posEnum) noexcept;

} // namespace Render
