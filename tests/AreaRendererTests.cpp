#include <doctest/doctest.h>
#include "render/AreaRenderer.h"
#include "core/Theme.h"

#include <algorithm>
#include <vector>

// Expected pixels are written as literals (0xAARRGGBB, premultiplied) worked
// out by hand from the rendering rules, so a change to the arithmetic in the
// renderer is not mirrored by the tests.

namespace {

constexpr uint32_t kHittable = 0x01000000u;   // see Render::ClearHittable

float Q(int level) { return static_cast<float>(level) / 255.f; }

struct Canvas {
    int w, h;
    std::vector<uint32_t> px;
    Canvas(int w_, int h_, uint32_t fill = 0xDEADBEEFu) : w(w_), h(h_), px(w_ * h_, fill) {}
    uint32_t& at(int x, int y) { return px[y * w + x]; }
    uint32_t* data() { return px.data(); }

    // Number of pixels in column x that were drawn (not left as the sentinel).
    int DrawnHeight(int x) const {
        int n = 0;
        for (int y = 0; y < h; ++y)
            if (px[y * w + x] != kHittable) ++n;
        return n;
    }
};

History Filled(int capacity, std::initializer_list<int> levels) {
    History h(capacity);
    for (int v : levels) h.Push(Q(v));
    return h;
}

} // namespace

TEST_SUITE("Render::ClearHittable") {

TEST_CASE("writes the sentinel only inside the sub-region") {
    Canvas c(5, 3, 0u);
    Render::ClearHittable(c.data(), c.w, 3, 2);   // stride 5, region 3x2
    for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x) {
            const bool inside = x < 3 && y < 2;
            CHECK(c.at(x, y) == (inside ? kHittable : 0u));
        }
}

} // TEST_SUITE("Render::ClearHittable")

TEST_SUITE("Render::AreaChart") {

constexpr uint32_t kLine = 0xFF0000u;   // red
constexpr uint32_t kFill = 0x0000FFu;   // blue

TEST_CASE("ignores null or empty targets") {
    History hist = Filled(4, { 255, 255, 255, 255 });
    Render::AreaChart(nullptr, 4, 4, 4, hist, kLine, 255, kFill, 255);

    Canvas c(4, 4);
    Render::AreaChart(c.data(), c.w, 0, 4, hist, kLine, 255, kFill, 255);
    Render::AreaChart(c.data(), c.w, 4, 0, hist, kLine, 255, kFill, 255);
    for (uint32_t p : c.px) CHECK(p == 0xDEADBEEFu);
}

TEST_CASE("an empty history leaves only the hittable background") {
    Canvas c(4, 4);
    Render::AreaChart(c.data(), c.w, c.w, c.h, History(4), kLine, 255, kFill, 255);
    for (uint32_t p : c.px) CHECK(p == kHittable);
}

TEST_CASE("clearFirst=false leaves the background alone") {
    Canvas c(4, 4);
    Render::AreaChart(c.data(), c.w, c.w, c.h, History(4), kLine, 255, kFill, 255,
                      false, false, /*clearFirst=*/false);
    for (uint32_t p : c.px) CHECK(p == 0xDEADBEEFu);
}

TEST_CASE("a full-scale sample fills the column with the line on top") {
    Canvas c(4, 8);
    History hist = Filled(4, { 255, 255, 255, 255 });
    Render::AreaChart(c.data(), c.w, c.w, c.h, hist, kLine, 255, kFill, 200);

    for (int x = 0; x < c.w; ++x) {
        CHECK(c.at(x, 0) == 0xFFFF0000u);                         // line
        for (int y = 1; y < c.h; ++y) CHECK(c.at(x, y) == 0xC80000C8u);   // fill at alpha 200
    }
}

TEST_CASE("height is proportional to the sample value") {
    // With h=5, level 51 maps to exactly 1 pixel and 102 to exactly 2.
    Canvas c(2, 5);
    History hist = Filled(2, { 51, 102 });
    Render::AreaChart(c.data(), c.w, c.w, c.h, hist, kLine, 255, kFill, 255);

    CHECK(c.DrawnHeight(0) == 1);
    CHECK(c.at(0, 4) == 0xFFFF0000u);

    CHECK(c.DrawnHeight(1) == 2);
    CHECK(c.at(1, 4) == 0xFF0000FFu);
    CHECK(c.at(1, 3) == 0xFFFF0000u);
}

TEST_CASE("a fractional top row is drawn as an anti-aliased line pixel") {
    // Level 25 at h=5 is 125/256 of a pixel: no full rows, one partial row
    // whose alpha is lineAlpha scaled by the fraction: 200 * 125 / 256 = 97.
    Canvas c(1, 5);
    History hist = Filled(1, { 25 });
    Render::AreaChart(c.data(), c.w, c.w, c.h, hist, kLine, 200, kFill, 255);

    CHECK(c.DrawnHeight(0) == 1);
    CHECK(c.at(0, 4) == 0x61610000u);
}

TEST_CASE("full rows with a fractional top row get both fill and a partial line") {
    // Level 128 at h=5 is 642/256 pixels: 2 full rows plus 130/256 of a third.
    // Line alpha 200 * 130 / 256 = 101.
    Canvas c(1, 5);
    History hist = Filled(1, { 128 });
    Render::AreaChart(c.data(), c.w, c.w, c.h, hist, kLine, 200, kFill, 255);

    CHECK(c.DrawnHeight(0) == 3);
    CHECK(c.at(0, 4) == 0xFF0000FFu);
    CHECK(c.at(0, 3) == 0xFF0000FFu);
    CHECK(c.at(0, 2) == 0x65650000u);
}

TEST_CASE("the graph fills from the right while the history is filling") {
    Canvas c(4, 4);
    History hist(4);
    hist.Push(1.f);
    Render::AreaChart(c.data(), c.w, c.w, c.h, hist, kLine, 255, kFill, 255);

    CHECK(c.DrawnHeight(0) == 0);
    CHECK(c.DrawnHeight(1) == 0);
    CHECK(c.DrawnHeight(2) == 0);
    CHECK(c.DrawnHeight(3) == 4);
}

TEST_CASE("a region inside a wider surface is drawn exactly like a standalone one") {
    // The app draws each graph into part of one surface, so the row pitch
    // (stride) is wider than the region. The region must come out identical to
    // drawing it on its own, and nothing outside it may change.
    constexpr uint32_t kBackground = 0xFF646464u;
    constexpr int kW = 6, kH = 8, kLeft = 4, kTop = 3;
    History hist = Filled(kW, { 0, 40, 128, 255, 90, 200 });

    bool gradient = false, smooth = false, blend = false;
    SUBCASE("plain")            {}
    SUBCASE("gradient, smooth") { gradient = true; smooth = true; }
    SUBCASE("blended")          { blend = true; }
    CAPTURE(gradient); CAPTURE(smooth); CAPTURE(blend);

    Canvas alone(kW, kH, kBackground);
    Render::AreaChart(alone.data(), alone.w, kW, kH, hist, kLine, 200, kFill, 180,
                      gradient, smooth, /*clearFirst=*/!blend, blend);

    Canvas surface(15, 12, kBackground);
    Render::AreaChart(&surface.at(kLeft, kTop), surface.w, kW, kH, hist, kLine, 200, kFill, 180,
                      gradient, smooth, /*clearFirst=*/!blend, blend);

    for (int y = 0; y < surface.h; ++y)
        for (int x = 0; x < surface.w; ++x) {
            CAPTURE(x); CAPTURE(y);
            const bool inside = x >= kLeft && x < kLeft + kW && y >= kTop && y < kTop + kH;
            CHECK(surface.at(x, y) == (inside ? alone.at(x - kLeft, y - kTop) : kBackground));
        }
}

TEST_SUITE("gradient") {

// Fill 0xFB6500 = (251, 101, 0). The four bands scale it by 0.65, 0.80, 0.95
// and 1.05, truncating: (163, 65, 0), (200, 80, 0), (238, 95, 0) and
// (255, 106, 0), where 251 * 1.05 = 263.55 saturates at 255.
constexpr uint32_t kGradFill = 0xFB6500u;

TEST_CASE("bands brighten from the bottom up and the top band saturates") {
    // h=8: two rows per band; the top row of band 3 is covered by the line.
    Canvas c(1, 8);
    History hist = Filled(1, { 255 });
    Render::AreaChart(c.data(), c.w, c.w, c.h, hist, kLine, 255, kGradFill, 255,
                      /*gradientEnabled=*/true);

    CHECK(c.at(0, 7) == 0xFFA34100u);
    CHECK(c.at(0, 6) == 0xFFA34100u);
    CHECK(c.at(0, 5) == 0xFFC85000u);
    CHECK(c.at(0, 4) == 0xFFC85000u);
    CHECK(c.at(0, 3) == 0xFFEE5F00u);
    CHECK(c.at(0, 2) == 0xFFEE5F00u);
    CHECK(c.at(0, 1) == 0xFFFF6A00u);
    CHECK(c.at(0, 0) == 0xFFFF0000u);   // line
}

TEST_CASE("a fractional top row takes the colour of its own band") {
    // Level 175 at h=8 is 1405/256 pixels: 5 full rows plus 125/256 of row 5,
    // which is in band 2 (0.95 -> 238, 95, 0) at alpha 255 * 125 / 256 = 124.
    Canvas c(1, 8);
    History hist = Filled(1, { 175 });
    Render::AreaChart(c.data(), c.w, c.w, c.h, hist, kLine, 255, kGradFill, 255,
                      /*gradientEnabled=*/true);

    CHECK(c.DrawnHeight(0) == 6);
    CHECK(c.at(0, 3) == 0xFFEE5F00u);   // last full row, band 2
    CHECK(c.at(0, 2) == 0x7C732E00u);   // partial row
}

} // TEST_SUITE("gradient")

TEST_SUITE("smoothing") {

TEST_CASE("smoothing spreads a spike over its neighbours with a 1-4-6-4-1 kernel") {
    History hist = Filled(5, { 0, 0, 255, 0, 0 });

    Canvas raw(5, 16);
    Render::AreaChart(raw.data(), raw.w, raw.w, raw.h, hist, kLine, 255, kFill, 255);
    CHECK(raw.DrawnHeight(0) == 0);
    CHECK(raw.DrawnHeight(1) == 0);
    CHECK(raw.DrawnHeight(2) == 16);
    CHECK(raw.DrawnHeight(3) == 0);
    CHECK(raw.DrawnHeight(4) == 0);

    Canvas smooth(5, 16);
    Render::AreaChart(smooth.data(), smooth.w, smooth.w, smooth.h, hist, kLine, 255, kFill, 255,
                      false, /*smoothEnabled=*/true);
    CHECK(smooth.DrawnHeight(0) == 1);
    CHECK(smooth.DrawnHeight(1) == 4);
    CHECK(smooth.DrawnHeight(2) == 6);
    CHECK(smooth.DrawnHeight(3) == 4);
    CHECK(smooth.DrawnHeight(4) == 1);
}

TEST_CASE("smoothing repeats the edge column past either end") {
    // Spike at the left edge: column 0 sees it as a, b and c (1+4+6 = 11/16),
    // column 1 as a and b (1+4 = 5/16), column 2 as a (1/16). Mirrored on the right.
    Canvas left(5, 16), right(5, 16);
    Render::AreaChart(left.data(), left.w, left.w, left.h, Filled(5, { 255, 0, 0, 0, 0 }),
                      kLine, 255, kFill, 255, false, /*smoothEnabled=*/true);
    Render::AreaChart(right.data(), right.w, right.w, right.h, Filled(5, { 0, 0, 0, 0, 255 }),
                      kLine, 255, kFill, 255, false, /*smoothEnabled=*/true);

    const int expected[5] = { 11, 5, 1, 0, 0 };
    for (int x = 0; x < 5; ++x) {
        CAPTURE(x);
        CHECK(left.DrawnHeight(x)      == expected[x]);
        CHECK(right.DrawnHeight(4 - x) == expected[x]);
    }
}

} // TEST_SUITE("smoothing")

TEST_SUITE("blendOver") {

TEST_CASE("blendOver composites onto the existing pixels") {
    Canvas c(1, 5, 0xFF000000u);   // opaque black underneath
    History hist = Filled(1, { 102 });   // exactly 2 pixels
    Render::AreaChart(c.data(), c.w, c.w, c.h, hist, kLine, 255, 0xFFFFFFu, 128,
                      false, false, /*clearFirst=*/false, /*blendOver=*/true);

    CHECK(c.at(0, 4) == 0xFF808080u);              // half-white fill over black
    CHECK(c.at(0, 3) == 0xFFFF0000u);              // opaque line replaces
    for (int y = 0; y < 3; ++y) CHECK(c.at(0, y) == 0xFF000000u);
}

TEST_CASE("blendOver does not composite fill under the line pixel") {
    // Over a transparent background a single blend of the line gives the line
    // colour exactly; blending fill first and then line would not.
    Canvas c(1, 5, 0u);
    History hist = Filled(1, { 51 });    // exactly 1 pixel
    Render::AreaChart(c.data(), c.w, c.w, c.h, hist, kLine, 128, kFill, 128,
                      false, false, /*clearFirst=*/false, /*blendOver=*/true);

    CHECK(c.at(0, 4) == 0x80800000u);
}

TEST_CASE("translucent fill and a partial line blend over grey with rounding") {
    // Background grey 100. Level 128 at h=5: 2 full rows + 130/256 of a third.
    //   Fill (white, alpha 128 = 0x80808080), inverse alpha 127:
    //     128 + round(100 * 127 / 255) = 128 + 50 = 178 (truncating gives 177).
    //   Partial line (red, alpha 200 * 130 / 256 = 101 = 0x65650000), inverse 154:
    //     red 101 + round(100 * 154 / 255) = 101 + 60 = 161; green, blue 60.
    Canvas c(1, 5, 0xFF646464u);
    History hist = Filled(1, { 128 });
    Render::AreaChart(c.data(), c.w, c.w, c.h, hist, kLine, 200, 0xFFFFFFu, 128,
                      false, false, /*clearFirst=*/false, /*blendOver=*/true);

    CHECK(c.at(0, 4) == 0xFFB2B2B2u);
    CHECK(c.at(0, 3) == 0xFFB2B2B2u);
    CHECK(c.at(0, 2) == 0xFFA13C3Cu);
    CHECK(c.at(0, 1) == 0xFF646464u);
    CHECK(c.at(0, 0) == 0xFF646464u);
}

} // TEST_SUITE("blendOver")

TEST_CASE("regions wider than the internal column buffer are fully drawn") {
    // The renderer precomputes column heights for up to 2048 columns.
    Canvas c(2100, 4);
    History hist(2100);
    for (int i = 0; i < 2100; ++i) hist.Push(1.f);
    Render::AreaChart(c.data(), c.w, c.w, c.h, hist, kLine, 255, kFill, 255);

    for (int x : { 0, 2047, 2048, 2099 }) {
        CAPTURE(x);
        CHECK(c.DrawnHeight(x) == 4);
    }
}

} // TEST_SUITE("Render::AreaChart")

TEST_SUITE("Render::RenderLabel") {

TEST_CASE("does nothing for empty text") {
    Canvas c(40, 20, kHittable);
    Render::RenderLabel(c.data(), c.w, c.w, c.h, L"", 0xFFFFFFu, 8, 0);
    Render::RenderLabel(c.data(), c.w, c.w, c.h, nullptr, 0xFFFFFFu, 8, 0);
    for (uint32_t p : c.px) CHECK(p == kHittable);
}

TEST_CASE("draws in the corner selected by the position") {
    // 0 = top-left, 1 = top-right, 2 = bottom-left, 3 = bottom-right.
    for (int pos = 0; pos < 4; ++pos) {
        CAPTURE(pos);
        Canvas c(120, 60, kHittable);
        Render::RenderLabel(c.data(), c.w, c.w, c.h, L"CPU", 0xFFFFFFu, 8, pos);

        int drawn = 0, minX = c.w, maxX = -1, minY = c.h, maxY = -1;
        for (int y = 0; y < c.h; ++y)
            for (int x = 0; x < c.w; ++x)
                if (c.at(x, y) != kHittable) {
                    ++drawn;
                    minX = std::min(minX, x); maxX = std::max(maxX, x);
                    minY = std::min(minY, y); maxY = std::max(maxY, y);
                }

        REQUIRE(drawn > 0);
        const bool right  = pos == 1 || pos == 3;
        const bool bottom = pos >= 2;
        if (right)  CHECK(minX >= c.w / 2); else CHECK(maxX < c.w / 2);
        if (bottom) CHECK(minY >= c.h / 2); else CHECK(maxY < c.h / 2);
    }
}

TEST_CASE("a label larger than its region is clipped to the region") {
    // 12x8 region inside a 40x30 surface: the text does not fit at 8 pt, and
    // nothing outside the region may be written in any position.
    constexpr int kLeft = 10, kTop = 8, kW = 12, kH = 8;
    for (int pos = 0; pos < 4; ++pos) {
        CAPTURE(pos);
        Canvas c(40, 30);
        Render::RenderLabel(&c.at(kLeft, kTop), c.w, kW, kH, L"CPU 100%", 0xFFFFFFu, 8, pos);

        for (int y = 0; y < c.h; ++y)
            for (int x = 0; x < c.w; ++x) {
                const bool inside = x >= kLeft && x < kLeft + kW && y >= kTop && y < kTop + kH;
                if (!inside) {
                    CAPTURE(x); CAPTURE(y);
                    CHECK(c.at(x, y) == 0xDEADBEEFu);
                }
            }
    }
}

} // TEST_SUITE("Render::RenderLabel")
