#pragma once
#include <cstdint>

struct SystemMetrics {
    float cpu;                 // 0.0 – 1.0
    float ram;                 // 0.0 – 1.0  (physical RAM in use)
    float pagesReadPerSec;     // raw pages/s read from disk to resolve faults (>= 0)
    float pagesWrittenPerSec;  // raw pages/s written to disk to free memory   (>= 0)
};

namespace Metrics {
    void          Init() noexcept;
    SystemMetrics Sample() noexcept;
}
