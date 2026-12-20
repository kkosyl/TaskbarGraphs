#pragma once
#include "core/History.h"

namespace Paging {

// Fixed full scale of both paging series, in pages/s (~40 MB/s at 4 KB pages).
// Light background paging stays a sliver at the bottom of the graph; heavier
// rates clamp at full height.
inline constexpr float kFullScale = 10000.f;

// Rebuilds the 0-1 display histories from the raw pages/s histories against
// the fixed kFullScale, so both series share one scale and stay comparable.
inline void Rescale(const ValueHistory& readRaw,    const ValueHistory& writtenRaw,
                    History& readOut,               History& writtenOut) noexcept {
    auto rebuild = [](const ValueHistory& raw, History& out) {
        out.Clear();
        for (int i = 0; i < raw.Count(); ++i) out.Push(raw.At(i) / kFullScale);
    };
    rebuild(readRaw,    readOut);
    rebuild(writtenRaw, writtenOut);
}

} // namespace Paging
