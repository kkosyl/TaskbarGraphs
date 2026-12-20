#pragma once
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <memory>

// 8-bit quantised ring buffer; 256 levels exceed the visible ~64px render height.
// Capacity is a number of samples. Callers convert a duration to samples using
// the sampling interval (see ResizeHistories in main.cpp).
class History {
public:
    explicit History(int capacitySamples = 60) {
        Resize(capacitySamples);
    }

    // Changing the capacity keeps the newest samples; an unchanged capacity is a
    // no-op. Re-applying settings used to call this unconditionally and blank
    // the graph every time.
    void Resize(int capacitySamples) {
        const int cap = std::max(1, capacitySamples);
        if (cap == capacity_ && buf_) return;

        auto next = std::make_unique<uint8_t[]>(cap);   // zero-initialised
        const int keep = std::min(count_, cap);
        for (int i = 0; i < keep; ++i)                  // reads the old buffer
            next[i] = At(count_ - keep + i);

        buf_      = std::move(next);
        capacity_ = cap;
        count_    = keep;
        head_     = keep % cap;
    }

    void Push(float value) noexcept {
        buf_[head_] = static_cast<uint8_t>(std::clamp(value, 0.f, 1.f) * 255.f + 0.5f);
        head_ = (head_ + 1) % capacity_;
        if (count_ < capacity_) ++count_;
    }

    // Returns the sample at logical index i (0 = oldest, Count()-1 = newest).
    [[nodiscard]] uint8_t At(int i) const noexcept {
        int oldest = (head_ - count_ + capacity_) % capacity_;
        return buf_[(oldest + i) % capacity_];
    }

    [[nodiscard]] int Count()    const noexcept { return count_; }
    [[nodiscard]] int Capacity() const noexcept { return capacity_; }

    // Peak value across samples that map to pixel column x (width total columns).
    // Maps against capacity so the graph fills right-to-left as data accumulates.
    [[nodiscard]] uint8_t ColumnPeak(int x, int width) const noexcept {
        if (width <= 0) return 0;
        int slotFirst = x * capacity_ / width;
        int slotLast  = (x + 1) * capacity_ / width;
        if (slotLast <= slotFirst) slotLast = slotFirst + 1;
        int emptySlots = capacity_ - count_;
        uint8_t peak = 0;
        for (int s = slotFirst; s < slotLast && s < capacity_; ++s) {
            if (s < emptySlots) continue;
            peak = std::max(peak, At(s - emptySlots));
        }
        return peak;
    }

private:
    std::unique_ptr<uint8_t[]> buf_;
    int capacity_ = 0;
    int head_     = 0;
    int count_    = 0;
};
