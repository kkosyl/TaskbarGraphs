#pragma once
#include <cstdint>

struct SystemMetrics {
    float cpu;      // 0.0 – 1.0
    float ram;      // 0.0 – 1.0  (physical RAM in use)
    float pagesRead; // 0.0 – 1.0  (pages read/sec, normalized to ~1000 pages/s)
};

namespace Metrics {
    void          Init() noexcept;
    SystemMetrics Sample() noexcept;
}
