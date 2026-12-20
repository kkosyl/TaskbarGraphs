#include <doctest/doctest.h>
#include "core/Settings.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>

namespace {

// Points SettingsIO at a fresh file in %TEMP% for the duration of a test,
// then removes it and restores the previous path. tests/main.cpp sets that
// previous path to a scratch file too, so nothing here touches real settings.
struct TempIni {
    std::wstring path;
    std::wstring previous;

    TempIni() {
        wchar_t dir[MAX_PATH]{};
        REQUIRE(::GetTempPathW(MAX_PATH, dir) != 0);
        path = std::wstring(dir) + L"TaskbarGraphsTests-" +
               std::to_wstring(::GetCurrentProcessId()) + L"-" +
               std::to_wstring(++s_counter) + L".ini";
        ::DeleteFileW(path.c_str());

        previous = SettingsIO::IniPath();   // already set by main, so no lookup
        REQUIRE(SettingsIO::SetIniPath(path.c_str()));
    }
    ~TempIni() {
        (void)SettingsIO::SetIniPath(previous.c_str());
        ::DeleteFileW(path.c_str());
    }
    TempIni(const TempIni&) = delete;
    TempIni& operator=(const TempIni&) = delete;

    void Write(const wchar_t* sec, const wchar_t* key, const wchar_t* value) const {
        ::WritePrivateProfileStringW(sec, key, value, path.c_str());
    }
    bool Exists() const {
        return ::GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    }

private:
    static inline int s_counter = 0;
};

Settings Loaded() {
    Settings s;
    // Start from values that differ from every default, so a field Load
    // forgets to set shows up as a mismatch.
    s.updateIntervalMs = -1; s.historySeconds = -1; s.startWithWindows = true;
    s.pauseWhenLocked = false; s.cpuWidthLogical = -1; s.ramWidthLogical = -1;
    s.stackedLayout = true; s.graphGapLogical = -1; s.fillAlpha = -1.f;
    s.cpuColor = 1; s.cpuGradient = true; s.ramColor = 1; s.ramGradient = true;
    for (int i = 0; i < 4; ++i) { s.cpuGradColors[i] = 1; s.ramGradColors[i] = 1; }
    s.pagesReadColor = 1; s.pagesWrittenColor = 1;
    s.showPagesRead = false; s.showPagesWritten = false; s.smoothGraph = true;
    s.showLabel = true; s.labelFontSize = -1; s.labelColor = 1; s.labelPosition = -1;
    s.offsetRight = -1; s.offsetLeft = -1; s.alignment = -1; s.logLevel = -1;

    SettingsIO::Load(s);
    return s;
}

// Settings fields are listed by hand in Loaded(), CheckEqual() and the
// round-trip test. If this fires, a field was added or removed: update those
// three places (and Load/Save), then the expected size.
static_assert(sizeof(Settings) == 120,
              "Settings changed: update the field lists in SettingsTests.cpp");

void CheckEqual(const Settings& a, const Settings& b) {
    CHECK(a.updateIntervalMs  == b.updateIntervalMs);
    CHECK(a.historySeconds    == b.historySeconds);
    CHECK(a.startWithWindows  == b.startWithWindows);
    CHECK(a.pauseWhenLocked   == b.pauseWhenLocked);
    CHECK(a.cpuWidthLogical   == b.cpuWidthLogical);
    CHECK(a.ramWidthLogical   == b.ramWidthLogical);
    CHECK(a.stackedLayout     == b.stackedLayout);
    CHECK(a.graphGapLogical   == b.graphGapLogical);
    CHECK(a.fillAlpha         == doctest::Approx(b.fillAlpha).epsilon(0.001));
    CHECK(a.cpuColor          == b.cpuColor);
    CHECK(a.cpuGradient       == b.cpuGradient);
    CHECK(a.ramColor          == b.ramColor);
    CHECK(a.ramGradient       == b.ramGradient);
    for (int i = 0; i < 4; ++i) {
        CAPTURE(i);
        CHECK(a.cpuGradColors[i] == b.cpuGradColors[i]);
        CHECK(a.ramGradColors[i] == b.ramGradColors[i]);
    }
    CHECK(a.pagesReadColor    == b.pagesReadColor);
    CHECK(a.pagesWrittenColor == b.pagesWrittenColor);
    CHECK(a.showPagesRead     == b.showPagesRead);
    CHECK(a.showPagesWritten  == b.showPagesWritten);
    CHECK(a.smoothGraph       == b.smoothGraph);
    CHECK(a.showLabel         == b.showLabel);
    CHECK(a.labelFontSize     == b.labelFontSize);
    CHECK(a.labelColor        == b.labelColor);
    CHECK(a.labelPosition     == b.labelPosition);
    CHECK(a.offsetRight       == b.offsetRight);
    CHECK(a.offsetLeft        == b.offsetLeft);
    CHECK(a.alignment         == b.alignment);
    CHECK(a.logLevel          == b.logLevel);
}

} // namespace

TEST_SUITE("SettingsIO") {

TEST_CASE("IniPath reports the path set for the tests") {
    TempIni ini;
    CHECK(std::wstring(SettingsIO::IniPath()) == ini.path);
}

TEST_CASE("SetIniPath rejects relative and over-long paths and keeps the current one") {
    TempIni ini;
    CHECK_FALSE(SettingsIO::SetIniPath(L"TaskbarGraphs.ini"));
    CHECK_FALSE(SettingsIO::SetIniPath(L"sub\\TaskbarGraphs.ini"));
    CHECK_FALSE(SettingsIO::SetIniPath(L"C:TaskbarGraphs.ini"));
    CHECK_FALSE(SettingsIO::SetIniPath(L"\\TaskbarGraphs.ini"));
    CHECK_FALSE(SettingsIO::SetIniPath((L"C:\\" + std::wstring(MAX_PATH, L'a')).c_str()));
    CHECK(std::wstring(SettingsIO::IniPath()) == ini.path);
}

TEST_CASE("a missing file loads the built-in defaults") {
    TempIni ini;
    REQUIRE_FALSE(ini.Exists());
    CheckEqual(Loaded(), Settings{});
}

TEST_CASE("every setting survives a save and load") {
    TempIni ini;

    Settings s;
    s.updateIntervalMs = 500;   s.historySeconds = 120;
    s.startWithWindows = true;  s.pauseWhenLocked = false;
    s.cpuWidthLogical  = 120;   s.ramWidthLogical = 64;
    s.stackedLayout    = true;  s.graphGapLogical = 12;
    s.fillAlpha        = 0.25f;
    s.cpuColor = 0x123456u;     s.cpuGradient = true;
    s.ramColor = 0xABCDEFu;     s.ramGradient = true;
    for (int i = 0; i < 4; ++i) {
        s.cpuGradColors[i] = 0x101010u * (i + 1);
        s.ramGradColors[i] = 0x0F0F0Fu * (i + 5);
    }
    s.pagesReadColor = 0x00FF00u; s.pagesWrittenColor = 0xFF00FFu;
    s.showPagesRead  = false;     s.showPagesWritten  = false;
    s.smoothGraph    = true;
    s.showLabel      = true;      s.labelFontSize = 14;
    s.labelColor     = 0x000000u; s.labelPosition = 3;
    s.offsetRight    = 25;        s.offsetLeft = 300;
    s.alignment      = 2;         s.logLevel = 4;

    SettingsIO::Save(s);
    REQUIRE(ini.Exists());
    CheckEqual(Loaded(), s);
}

TEST_CASE("out-of-range values are clamped on load") {
    TempIni ini;

    SUBCASE("below the minimum") {
        ini.Write(L"General",    L"UpdateIntervalMs", L"10");
        ini.Write(L"General",    L"HistorySeconds",   L"1");
        ini.Write(L"Appearance", L"CpuWidthLogical",  L"0");
        ini.Write(L"Appearance", L"RamWidthLogical",  L"-50");
        ini.Write(L"Appearance", L"GraphGapLogical",  L"-5");
        ini.Write(L"Appearance", L"FillAlpha",        L"-0.5");
        ini.Write(L"Labels",     L"FontSize",         L"1");
        ini.Write(L"Labels",     L"Position",         L"-1");
        ini.Write(L"Taskbar",    L"OffsetRight",      L"-10");
        ini.Write(L"Taskbar",    L"OffsetLeft",       L"-10");
        ini.Write(L"Taskbar",    L"Alignment",        L"-1");
        ini.Write(L"Advanced",   L"LogLevel",         L"-3");

        const Settings s = Loaded();
        CHECK(s.updateIntervalMs == 250);
        CHECK(s.historySeconds   == 5);
        CHECK(s.cpuWidthLogical  == 20);
        CHECK(s.ramWidthLogical  == 20);
        CHECK(s.graphGapLogical  == 0);
        CHECK(s.fillAlpha        == 0.f);
        CHECK(s.labelFontSize    == 6);
        CHECK(s.labelPosition    == 0);
        CHECK(s.offsetRight      == 0);
        CHECK(s.offsetLeft       == 0);
        CHECK(s.alignment        == 0);
        CHECK(s.logLevel         == 0);
    }

    SUBCASE("above the maximum") {
        ini.Write(L"General",    L"UpdateIntervalMs", L"99999");
        ini.Write(L"General",    L"HistorySeconds",   L"5000");
        ini.Write(L"Appearance", L"CpuWidthLogical",  L"1000");
        ini.Write(L"Appearance", L"RamWidthLogical",  L"401");
        ini.Write(L"Appearance", L"GraphGapLogical",  L"41");
        ini.Write(L"Appearance", L"FillAlpha",        L"3.5");
        ini.Write(L"Labels",     L"FontSize",         L"100");
        ini.Write(L"Labels",     L"Position",         L"9");
        ini.Write(L"Taskbar",    L"OffsetRight",      L"999");
        ini.Write(L"Taskbar",    L"OffsetLeft",       L"999");
        ini.Write(L"Taskbar",    L"Alignment",        L"7");
        ini.Write(L"Advanced",   L"LogLevel",         L"9");

        const Settings s = Loaded();
        CHECK(s.updateIntervalMs == 10000);
        CHECK(s.historySeconds   == 600);
        CHECK(s.cpuWidthLogical  == 400);
        CHECK(s.ramWidthLogical  == 400);
        CHECK(s.graphGapLogical  == 40);
        CHECK(s.fillAlpha        == 1.f);
        CHECK(s.labelFontSize    == 24);
        CHECK(s.labelPosition    == 3);
        CHECK(s.offsetRight      == 400);
        CHECK(s.offsetLeft       == 400);
        CHECK(s.alignment        == 2);
        CHECK(s.logLevel         == 4);
    }
}

TEST_CASE("any non-zero number counts as true for on/off settings") {
    TempIni ini;
    ini.Write(L"General",    L"StartWithWindows", L"2");
    ini.Write(L"Advanced",   L"PauseWhenLocked",  L"0");
    ini.Write(L"Appearance", L"SmoothGraph",      L"-1");

    const Settings s = Loaded();
    CHECK(s.startWithWindows);
    CHECK_FALSE(s.pauseWhenLocked);
    CHECK(s.smoothGraph);
}

TEST_CASE("values that do not parse keep their defaults") {
    TempIni ini;
    ini.Write(L"Appearance", L"FillAlpha",  L"abc");
    ini.Write(L"Appearance", L"CpuColor",   L"xyz");
    ini.Write(L"Labels",     L"LabelColor", L"#00FF00");

    const Settings s = Loaded();
    const Settings defaults;
    CHECK(s.fillAlpha  == defaults.fillAlpha);
    CHECK(s.cpuColor   == defaults.cpuColor);
    CHECK(s.labelColor == defaults.labelColor);
}

TEST_CASE("a non-finite FillAlpha keeps the default") {
    TempIni ini;
    SUBCASE("nan") { ini.Write(L"Appearance", L"FillAlpha", L"nan"); }
    SUBCASE("inf") { ini.Write(L"Appearance", L"FillAlpha", L"inf"); }
    CHECK(Loaded().fillAlpha == Settings{}.fillAlpha);
}

TEST_CASE("colours are read as hexadecimal in either case") {
    TempIni ini;
    ini.Write(L"Appearance", L"CpuColor",   L"ff8000");
    ini.Write(L"Labels",     L"LabelColor", L"00FF7F");

    const Settings s = Loaded();
    CHECK(s.cpuColor   == 0xFF8000u);
    CHECK(s.labelColor == 0x00FF7Fu);
}

TEST_CASE("the legacy combined graph width is split between CPU and RAM") {
    TempIni ini;
    ini.Write(L"Appearance", L"GraphWidthLogical", L"300");

    SUBCASE("when neither new width is set") {
        const Settings s = Loaded();
        CHECK(s.cpuWidthLogical == 150);
        CHECK(s.ramWidthLogical == 150);
    }
    SUBCASE("an odd width rounds each half down") {
        ini.Write(L"Appearance", L"GraphWidthLogical", L"301");
        const Settings s = Loaded();
        CHECK(s.cpuWidthLogical == 150);
        CHECK(s.ramWidthLogical == 150);
    }
    SUBCASE("each half is still clamped") {
        ini.Write(L"Appearance", L"GraphWidthLogical", L"1000");
        const Settings s = Loaded();
        CHECK(s.cpuWidthLogical == 400);
        CHECK(s.ramWidthLogical == 400);
    }
    SUBCASE("the new per-graph widths win when present") {
        ini.Write(L"Appearance", L"CpuWidthLogical", L"40");
        const Settings s = Loaded();
        CHECK(s.cpuWidthLogical == 40);
        CHECK(s.ramWidthLogical == 150);
    }
}

TEST_CASE("the legacy PageFileColor is used for pages read") {
    TempIni ini;
    ini.Write(L"Appearance", L"PageFileColor", L"112233");

    SUBCASE("when PagesReadColor is missing") {
        CHECK(Loaded().pagesReadColor == 0x112233u);
    }
    SUBCASE("but PagesReadColor wins when present") {
        ini.Write(L"Appearance", L"PagesReadColor", L"445566");
        CHECK(Loaded().pagesReadColor == 0x445566u);
    }
}

} // TEST_SUITE("SettingsIO")
