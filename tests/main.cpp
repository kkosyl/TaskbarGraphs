#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>
#include "core/Settings.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    // Point the settings at a scratch file before any test runs. Settings
    // otherwise resolve to TaskbarGraphs.ini next to the exe, which for a
    // Release build of the tests is the app's own live settings file.
    wchar_t dir[MAX_PATH]{};
    if (::GetTempPathW(MAX_PATH, dir) == 0) {
        std::fprintf(stderr, "GetTempPathW failed\n");
        return 1;
    }
    const std::wstring sandbox = std::wstring(dir) + L"TaskbarGraphsTests-" +
                                 std::to_wstring(::GetCurrentProcessId()) + L"-default.ini";
    if (!SettingsIO::SetIniPath(sandbox.c_str())) {
        std::fprintf(stderr, "could not point settings at a scratch file\n");
        return 1;
    }

    doctest::Context context(argc, argv);
    const int result = context.run();

    ::DeleteFileW(sandbox.c_str());
    return result;
}
