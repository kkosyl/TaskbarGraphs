#include "Metrics.h"
#include "Log.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <pdh.h>
#pragma comment(lib, "pdh.lib")
#include <algorithm>

static constexpr wchar_t kPdhCpuPath[]   = L"\\Processor Information(_Total)\\% Processor Time";
// Pages Input/sec and Pages Output/sec count pages, not I/O operations
// (Page Reads/sec and Page Writes/sec), so they read as "pages read/written".
static constexpr wchar_t kPdhPagesInPath[]  = L"\\Memory\\Pages Input/sec";
static constexpr wchar_t kPdhPagesOutPath[] = L"\\Memory\\Pages Output/sec";

static bool         s_usePdh        = false;
static PDH_HQUERY   s_pdhCpuQuery   = nullptr;
static PDH_HCOUNTER s_pdhCpuCounter = nullptr;

static PDH_HQUERY   s_pdhMemQuery         = nullptr;
static PDH_HCOUNTER s_pdhPagesInCounter   = nullptr;
static PDH_HCOUNTER s_pdhPagesOutCounter  = nullptr;

static ULARGE_INTEGER s_prevIdle{}, s_prevKernel{}, s_prevUser{};

static ULARGE_INTEGER ToULI(FILETIME ft) noexcept {
    ULARGE_INTEGER u;
    u.LowPart  = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return u;
}

void Metrics::Init() noexcept {
    // GetSystemInfo only reports the *current* processor group, so it caps at 64
    // and this branch could never fire on the machines that need it.
    // GetSystemTimes has the same per-group limitation, hence the PDH fallback.
    const DWORD cpuCount = ::GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    if (cpuCount > 64) {
        if (PdhOpenQueryW(nullptr, 0, &s_pdhCpuQuery) == ERROR_SUCCESS &&
            PdhAddEnglishCounterW(s_pdhCpuQuery, kPdhCpuPath, 0, &s_pdhCpuCounter) == ERROR_SUCCESS)
        {
            PdhCollectQueryData(s_pdhCpuQuery);
            s_usePdh = true;
            LOG_INFO("Metrics: using PDH (>64 processors)");
        } else {
            LOG_WARN("Metrics: PDH init failed, falling back to GetSystemTimes");
        }
    }

    // Paging counters share one query. Each is added on its own so a missing
    // counter only loses its own series.
    PDH_STATUS st = PdhOpenQueryW(nullptr, 0, &s_pdhMemQuery);
    if (st == ERROR_SUCCESS) {
        st = PdhAddEnglishCounterW(s_pdhMemQuery, kPdhPagesInPath, 0, &s_pdhPagesInCounter);
        if (st != ERROR_SUCCESS) {
            s_pdhPagesInCounter = nullptr;
            LOG_WARN("Metrics: cannot add Pages Input/sec counter (PDH 0x%08lX)", static_cast<unsigned long>(st));
        }
        st = PdhAddEnglishCounterW(s_pdhMemQuery, kPdhPagesOutPath, 0, &s_pdhPagesOutCounter);
        if (st != ERROR_SUCCESS) {
            s_pdhPagesOutCounter = nullptr;
            LOG_WARN("Metrics: cannot add Pages Output/sec counter (PDH 0x%08lX)", static_cast<unsigned long>(st));
        }
        if (s_pdhPagesInCounter || s_pdhPagesOutCounter) {
            PdhCollectQueryData(s_pdhMemQuery);   // rate counters need a first sample
            LOG_INFO("Metrics: paging counters ready (read=%d written=%d)",
                     s_pdhPagesInCounter ? 1 : 0, s_pdhPagesOutCounter ? 1 : 0);
        } else {
            PdhCloseQuery(s_pdhMemQuery);
            s_pdhMemQuery = nullptr;
        }
    } else {
        s_pdhMemQuery = nullptr;
        LOG_WARN("Metrics: cannot open PDH query for paging (PDH 0x%08lX)", static_cast<unsigned long>(st));
    }

    FILETIME idle, kernel, user;
    if (::GetSystemTimes(&idle, &kernel, &user)) {
        s_prevIdle   = ToULI(idle);
        s_prevKernel = ToULI(kernel);
        s_prevUser   = ToULI(user);
    }
}

static float SampleCpuSystemTimes() noexcept {
    FILETIME idle, kernel, user;
    if (!::GetSystemTimes(&idle, &kernel, &user)) return 0.f;

    ULARGE_INTEGER curIdle   = ToULI(idle);
    ULARGE_INTEGER curKernel = ToULI(kernel);
    ULARGE_INTEGER curUser   = ToULI(user);

    ULONGLONG dIdle   = curIdle.QuadPart   - s_prevIdle.QuadPart;
    ULONGLONG dKernel = curKernel.QuadPart - s_prevKernel.QuadPart;
    ULONGLONG dUser   = curUser.QuadPart   - s_prevUser.QuadPart;

    s_prevIdle   = curIdle;
    s_prevKernel = curKernel;
    s_prevUser   = curUser;

    ULONGLONG total = dKernel + dUser;
    if (total == 0) return 0.f;

    float used = static_cast<float>(total - dIdle) / static_cast<float>(total);
    return std::clamp(used, 0.f, 1.f);
}

static float SampleCpuPdh() noexcept {
    if (PdhCollectQueryData(s_pdhCpuQuery) != ERROR_SUCCESS) return 0.f;
    PDH_FMT_COUNTERVALUE val{};
    if (PdhGetFormattedCounterValue(s_pdhCpuCounter, PDH_FMT_DOUBLE, nullptr, &val) != ERROR_SUCCESS)
        return 0.f;
    return std::clamp(static_cast<float>(val.doubleValue / 100.0), 0.f, 1.f);
}

static float ReadRate(PDH_HCOUNTER counter) noexcept {
    if (!counter) return 0.f;
    PDH_FMT_COUNTERVALUE val{};
    if (PdhGetFormattedCounterValue(counter, PDH_FMT_DOUBLE, nullptr, &val) != ERROR_SUCCESS)
        return 0.f;
    return std::max(0.f, static_cast<float>(val.doubleValue));
}

SystemMetrics Metrics::Sample() noexcept {
    SystemMetrics m{};

    m.cpu = s_usePdh ? SampleCpuPdh() : SampleCpuSystemTimes();

    MEMORYSTATUSEX ms{ sizeof(ms) };
    if (::GlobalMemoryStatusEx(&ms)) {
        DWORDLONG physUsed = ms.ullTotalPhys - ms.ullAvailPhys;
        m.ram = std::clamp(
            static_cast<float>(physUsed) / static_cast<float>(ms.ullTotalPhys), 0.f, 1.f);
    }

    if (s_pdhMemQuery && PdhCollectQueryData(s_pdhMemQuery) == ERROR_SUCCESS) {
        m.pagesReadPerSec    = ReadRate(s_pdhPagesInCounter);
        m.pagesWrittenPerSec = ReadRate(s_pdhPagesOutCounter);
    }

    return m;
}
