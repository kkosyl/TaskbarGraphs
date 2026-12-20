#include <doctest/doctest.h>
#include "core/History.h"

#include <vector>

namespace {

// A value that History quantises back to exactly `level`.
float Q(int level) { return static_cast<float>(level) / 255.f; }

std::vector<int> Contents(const History& h) {
    std::vector<int> out;
    for (int i = 0; i < h.Count(); ++i) out.push_back(h.At(i));
    return out;
}

std::vector<float> Contents(const ValueHistory& h) {
    std::vector<float> out;
    for (int i = 0; i < h.Count(); ++i) out.push_back(h.At(i));
    return out;
}

} // namespace

TEST_SUITE("History") {

TEST_CASE("starts empty with the requested capacity") {
    History h(10);
    CHECK(h.Count() == 0);
    CHECK(h.Capacity() == 10);
}

TEST_CASE("capacity is at least one sample") {
    History h(0);
    CHECK(h.Capacity() == 1);
    h.Resize(-5);
    CHECK(h.Capacity() == 1);
}

TEST_CASE("Push quantises to 8 bits and clamps to [0, 1]") {
    History h(8);
    h.Push(0.f);
    h.Push(1.f);
    h.Push(0.5f);       // 127.5 + 0.5 rounds to 128
    h.Push(-3.f);
    h.Push(7.f);
    CHECK(Contents(h) == std::vector<int>{ 0, 255, 128, 0, 255 });
}

TEST_CASE("wraps around and keeps the newest samples in order") {
    History h(3);
    for (int v : { 10, 20, 30, 40, 50 }) h.Push(Q(v));
    CHECK(h.Count() == 3);
    CHECK(Contents(h) == std::vector<int>{ 30, 40, 50 });
}

TEST_CASE("growing keeps every sample and continues after them") {
    History h(3);
    for (int v : { 10, 20, 30, 40 }) h.Push(Q(v));
    h.Resize(5);
    CHECK(h.Capacity() == 5);
    CHECK(Contents(h) == std::vector<int>{ 20, 30, 40 });

    h.Push(Q(50));
    CHECK(Contents(h) == std::vector<int>{ 20, 30, 40, 50 });
}

TEST_CASE("shrinking keeps the newest samples") {
    History h(5);
    for (int v : { 10, 20, 30, 40, 50 }) h.Push(Q(v));
    h.Resize(2);
    CHECK(Contents(h) == std::vector<int>{ 40, 50 });

    h.Push(Q(60));
    CHECK(Contents(h) == std::vector<int>{ 50, 60 });
}

TEST_CASE("resizing to the same capacity keeps the data") {
    History h(4);
    for (int v : { 10, 20, 30 }) h.Push(Q(v));
    h.Resize(4);
    CHECK(Contents(h) == std::vector<int>{ 10, 20, 30 });
}

TEST_CASE("Clear drops samples but keeps the capacity") {
    History h(4);
    for (int v : { 10, 20, 30 }) h.Push(Q(v));
    h.Clear();
    CHECK(h.Count() == 0);
    CHECK(h.Capacity() == 4);

    h.Push(Q(99));
    CHECK(Contents(h) == std::vector<int>{ 99 });
}

TEST_CASE("ColumnPeak returns 0 for a non-positive width") {
    History h(4);
    h.Push(1.f);
    CHECK(h.ColumnPeak(0, 0) == 0);
    CHECK(h.ColumnPeak(0, -1) == 0);
}

TEST_CASE("ColumnPeak fills from the right while the history is filling") {
    History h(4);
    h.Push(Q(100));
    CHECK(h.ColumnPeak(0, 4) == 0);
    CHECK(h.ColumnPeak(1, 4) == 0);
    CHECK(h.ColumnPeak(2, 4) == 0);
    CHECK(h.ColumnPeak(3, 4) == 100);

    h.Push(Q(150));
    CHECK(h.ColumnPeak(1, 4) == 0);
    CHECK(h.ColumnPeak(2, 4) == 100);
    CHECK(h.ColumnPeak(3, 4) == 150);
}

TEST_CASE("ColumnPeak takes the maximum of the samples in a column") {
    History h(4);
    for (int v : { 10, 20, 40, 30 }) h.Push(Q(v));
    CHECK(h.ColumnPeak(0, 2) == 20);
    CHECK(h.ColumnPeak(1, 2) == 40);
    CHECK(h.ColumnPeak(0, 1) == 40);
}

TEST_CASE("ColumnPeak repeats samples when there are more columns than samples") {
    History h(2);
    h.Push(Q(10));
    h.Push(Q(20));
    CHECK(h.ColumnPeak(0, 4) == 10);
    CHECK(h.ColumnPeak(1, 4) == 10);
    CHECK(h.ColumnPeak(2, 4) == 20);
    CHECK(h.ColumnPeak(3, 4) == 20);
}

TEST_CASE("ColumnPeak with a width that does not divide the capacity") {
    // 3 samples over 2 columns: column 0 covers slot 0, column 1 slots 1 and 2.
    History h(3);
    for (int v : { 10, 20, 30 }) h.Push(Q(v));
    CHECK(h.ColumnPeak(0, 2) == 10);
    CHECK(h.ColumnPeak(1, 2) == 30);
}

TEST_CASE("ColumnPeak never drops a sample, whatever the width") {
    // A single spike anywhere in the history must show up in some column, and
    // the columns must not invent a spike that is not there.
    for (int cap : { 3, 7, 60 }) {
        for (int width : { 1, 2, 5, 50, 80, 128 }) {
            for (int spike = 0; spike < cap; ++spike) {
                CAPTURE(cap); CAPTURE(width); CAPTURE(spike);
                History h(cap);
                for (int i = 0; i < cap; ++i) h.Push(i == spike ? 1.f : 0.f);

                int columnsWithSpike = 0;
                for (int x = 0; x < width; ++x)
                    if (h.ColumnPeak(x, width) == 255) ++columnsWithSpike;

                CHECK(columnsWithSpike >= 1);
                // No more columns than the spike's share of the width, rounded up.
                CHECK(columnsWithSpike <= (width + cap - 1) / cap);
            }
        }
    }
}

TEST_CASE("ColumnPeak puts the newest sample in the rightmost column") {
    for (int cap : { 3, 7, 60 }) {
        for (int width : { 2, 5, 50, 80 }) {
            CAPTURE(cap); CAPTURE(width);
            History h(cap);
            for (int i = 0; i < cap - 1; ++i) h.Push(0.f);
            h.Push(1.f);
            CHECK(h.ColumnPeak(width - 1, width) == 255);
        }
    }
}

} // TEST_SUITE("History")

TEST_SUITE("ValueHistory") {

TEST_CASE("stores raw values and clamps negatives to zero") {
    ValueHistory h(4);
    h.Push(1234.5f);
    h.Push(-8.f);
    CHECK(Contents(h) == std::vector<float>{ 1234.5f, 0.f });
}

TEST_CASE("Max is zero when empty and tracks the largest stored value") {
    ValueHistory h(3);
    CHECK(h.Max() == 0.f);
    for (float v : { 5.f, 900.f, 12.f }) h.Push(v);
    CHECK(h.Max() == 900.f);

    // 900 falls out of the window once three newer values arrive.
    for (float v : { 1.f, 2.f, 3.f }) h.Push(v);
    CHECK(h.Max() == 3.f);
}

TEST_CASE("resizing keeps the newest values") {
    ValueHistory h(4);
    for (float v : { 1.f, 2.f, 3.f, 4.f, 5.f }) h.Push(v);
    CHECK(Contents(h) == std::vector<float>{ 2.f, 3.f, 4.f, 5.f });

    h.Resize(2);
    CHECK(Contents(h) == std::vector<float>{ 4.f, 5.f });

    h.Resize(6);
    h.Push(6.f);
    CHECK(Contents(h) == std::vector<float>{ 4.f, 5.f, 6.f });
}

} // TEST_SUITE("ValueHistory")
