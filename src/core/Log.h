#pragma once
#include <cstdio>

enum class LogLevel { None = 0, Error, Warn, Info, Debug };

namespace Log {
    void   Init(LogLevel level, const wchar_t* path) noexcept;
    void   Write(LogLevel level, const char* fmt, ...) noexcept;
    void   Flush() noexcept;
}

#define LOG_ERR(fmt,...)  Log::Write(LogLevel::Error, fmt, ##__VA_ARGS__)
#define LOG_WARN(fmt,...) Log::Write(LogLevel::Warn,  fmt, ##__VA_ARGS__)
#define LOG_INFO(fmt,...) Log::Write(LogLevel::Info,  fmt, ##__VA_ARGS__)
#define LOG_DBG(fmt,...)  Log::Write(LogLevel::Debug, fmt, ##__VA_ARGS__)
