#include <doctest/doctest.h>
#include "core/Theme.h"

TEST_SUITE("Theme::PremulArgb") {

TEST_CASE("opaque alpha keeps the colour unchanged") {
    CHECK(Theme::PremulArgb(0xFF8040u, 255) == 0xFFFF8040u);
    CHECK(Theme::PremulArgb(0x000000u, 255) == 0xFF000000u);
}

TEST_CASE("zero alpha gives fully transparent black") {
    CHECK(Theme::PremulArgb(0xFFFFFFu, 0) == 0x00000000u);
}

TEST_CASE("channels are scaled by alpha") {
    CHECK(Theme::PremulArgb(0xFFFFFFu, 128) == 0x80808080u);
    CHECK(Theme::PremulArgb(0xFF0000u, 128) == 0x80800000u);
    CHECK(Theme::PremulArgb(0x00FF00u,  51) == 0x33003300u);
}

TEST_CASE("bits above the RGB channels are ignored") {
    CHECK(Theme::PremulArgb(0xAB123456u, 255) == Theme::PremulArgb(0x00123456u, 255));
}

} // TEST_SUITE("Theme::PremulArgb")
