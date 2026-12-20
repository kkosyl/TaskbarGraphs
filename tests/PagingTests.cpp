#include <doctest/doctest.h>
#include "core/Paging.h"

#include <vector>

namespace {

ValueHistory Raw(std::initializer_list<float> values) {
    ValueHistory h(8);
    for (float v : values) h.Push(v);
    return h;
}

std::vector<int> Levels(const History& h) {
    std::vector<int> out;
    for (int i = 0; i < h.Count(); ++i) out.push_back(h.At(i));
    return out;
}

} // namespace

TEST_SUITE("Paging::Rescale") {

TEST_CASE("both series are scaled against the fixed full scale") {
    const float full = Paging::kFullScale;
    ValueHistory read = Raw({ full / 2, full / 10 }), written = Raw({ full / 4 });
    History readOut(8), writtenOut(8);

    Paging::Rescale(read, written, readOut, writtenOut);
    CHECK(Levels(readOut)    == std::vector<int>{ 128, 26 });   // 0.5, 0.1 of 255
    CHECK(Levels(writtenOut) == std::vector<int>{ 64 });        // 0.25
}

TEST_CASE("quiet paging stays low instead of being stretched to full height") {
    ValueHistory read = Raw({ 50.f }), written = Raw({ 20.f });
    History readOut(8), writtenOut(8);

    Paging::Rescale(read, written, readOut, writtenOut);
    CHECK(Levels(readOut)    == std::vector<int>{ 1 });
    CHECK(Levels(writtenOut) == std::vector<int>{ 1 });
}

TEST_CASE("rates above the full scale clamp to full height") {
    ValueHistory read = Raw({ Paging::kFullScale * 5 }), written = Raw({ Paging::kFullScale });
    History readOut(8), writtenOut(8);

    Paging::Rescale(read, written, readOut, writtenOut);
    CHECK(Levels(readOut)    == std::vector<int>{ 255 });
    CHECK(Levels(writtenOut) == std::vector<int>{ 255 });
}

TEST_CASE("the outputs are replaced, not appended to") {
    ValueHistory read = Raw({ Paging::kFullScale }), written = Raw({});
    History readOut(8), writtenOut(8);
    for (int i = 0; i < 5; ++i) { readOut.Push(0.3f); writtenOut.Push(0.3f); }

    Paging::Rescale(read, written, readOut, writtenOut);
    CHECK(Levels(readOut) == std::vector<int>{ 255 });
    CHECK(writtenOut.Count() == 0);
}

} // TEST_SUITE("Paging::Rescale")
