#include "Log.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdarg>
#include <ctime>
#include <share.h>

static LogLevel s_level = LogLevel::Warn;
static FILE*    s_file  = nullptr;
static CRITICAL_SECTION s_cs;

void Log::Init(LogLevel level, const wchar_t* path) noexcept {
    s_level = level;
    InitializeCriticalSectionAndSpinCount(&s_cs, 1000);
    // Binary append, NOT "ccs=UTF-8": the ccs flags put the stream in wide
    // orientation, and Write() formats with narrow fprintf, which then silently
    // writes nothing at all - the file ended up holding just a BOM.
    // _wfsopen with _SH_DENYWR, not _wfopen_s: fopen takes the file exclusively,
    // so the log could not be read while the app was still running - which is
    // precisely when you want to read it.
    if (path && *path)
        s_file = _wfsopen(path, L"ab", _SH_DENYWR);
}

void Log::Write(LogLevel level, const char* fmt, ...) noexcept {
    if (level > s_level || !fmt) return;

    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    const char* tag = level == LogLevel::Error ? "ERR" :
                      level == LogLevel::Warn  ? "WRN" :
                      level == LogLevel::Info  ? "INF" : "DBG";

    SYSTEMTIME st;
    ::GetLocalTime(&st);

    EnterCriticalSection(&s_cs);
    FILE* out = s_file ? s_file : stderr;
    fprintf(out, "[%02d:%02d:%02d.%03d][%s] %s\n",
            st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, tag, buf);
    // Flush per line: the log exists to explain misbehaviour, and buffered tail
    // output is exactly what gets lost when the process is killed or crashes.
    fflush(out);
    LeaveCriticalSection(&s_cs);
}

void Log::Flush() noexcept {
    if (s_file) fflush(s_file);
}
