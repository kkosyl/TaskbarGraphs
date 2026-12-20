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

    // Drops every sample but keeps the capacity.
    void Clear() noexcept {
        head_  = 0;
        count_ = 0;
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

// Unquantised ring buffer of raw values (e.g. pages/s) for series that are
// auto-scaled at draw time; the scale changes over time, so the 8-bit History
// cannot store them directly. Same capacity semantics as History.
class ValueHistory {
public:
    explicit ValueHistory(int capacitySamples = 60) {
        Resize(capacitySamples);
    }

    void Resize(int capacitySamples) {
        const int cap = std::max(1, capacitySamples);
        if (cap == capacity_ && buf_) return;

        auto next = std::make_unique<float[]>(cap);     // zero-initialised
        const int keep = std::min(count_, cap);
        for (int i = 0; i < keep; ++i)
            next[i] = At(count_ - keep + i);

        buf_      = std::move(next);
        capacity_ = cap;
        count_    = keep;
        head_     = keep % cap;
    }

    void Push(float value) noexcept {
        buf_[head_] = std::max(0.f, value);
        head_ = (head_ + 1) % capacity_;
        if (count_ < capacity_) ++count_;
    }

    // 0 = oldest, Count()-1 = newest.
    [[nodiscard]] float At(int i) const noexcept {
        int oldest = (head_ - count_ + capacity_) % capacity_;
        return buf_[(oldest + i) % capacity_];
    }

    [[nodiscard]] float Max() const noexcept {
        float m = 0.f;
        for (int i = 0; i < count_; ++i) m = std::max(m, At(i));
        return m;
    }

    [[nodiscard]] int Count()    const noexcept { return count_; }
    [[nodiscard]] int Capacity() const noexcept { return capacity_; }

private:
    std::unique_ptr<float[]> buf_;
    int capacity_ = 0;
    int head_     = 0;
    int count_    = 0;
};
