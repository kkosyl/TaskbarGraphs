#include "SettingsDialog.h"
#include "DarkMode.h"
#include "resource.h"
#include "core/Settings.h"
#include <commctrl.h>
#include <commdlg.h>
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#include <cstdio>
#include <algorithm>
#include <cstdlib>

static Settings* s_dlgSettings  = nullptr;
static HWND      s_hwndParent   = nullptr;
static COLORREF  s_customColors[16]{};

// ── Predefined option tables ──────────────────────────────────────────────────

static const int         kIntervalMs[]    = { 250, 500, 1000, 2000, 5000, 10000 };
static const wchar_t*    kIntervalLabels[]= { L"250 ms", L"500 ms", L"1 sec", L"2 sec", L"5 sec", L"10 sec" };
static constexpr int     kIntervalCount   = 6;

static const int         kHistorySec[]   = { 10, 30, 60, 120, 300, 600 };
static const wchar_t*    kHistoryLabels[]= { L"10 sec", L"30 sec", L"1 min", L"2 min", L"5 min", L"10 min" };
static constexpr int     kHistoryCount   = 6;

// ── Color button helpers ──────────────────────────────────────────────────────

// Each color button shows the hex code; the swatch beside it shows the color.
struct ColorControl { int btn; int swatch; };
static constexpr ColorControl kColorControls[] = {
    { IDC_CPU_COLOR_BTN,      IDC_CPU_COLOR_SWATCH      },
    { IDC_RAM_COLOR_BTN,      IDC_RAM_COLOR_SWATCH      },
    { IDC_PF_COLOR_BTN,       IDC_PF_COLOR_SWATCH       },
    { IDC_PF_WRITE_COLOR_BTN, IDC_PF_WRITE_COLOR_SWATCH },
    { IDC_LABEL_COLOR_BTN,    IDC_LABEL_COLOR_SWATCH    },
};

static void SetColorBtn(HWND hDlg, int id, uint32_t color) noexcept {
    wchar_t buf[8];
    swprintf_s(buf, L"%06X", color & 0x00FFFFFFu);
    ::SetDlgItemTextW(hDlg, id, buf);
    for (const ColorControl& c : kColorControls)
        if (c.btn == id) ::InvalidateRect(::GetDlgItem(hDlg, c.swatch), nullptr, FALSE);
}

static uint32_t GetColorBtn(HWND hDlg, int id) noexcept {
    wchar_t buf[8]{};
    ::GetDlgItemTextW(hDlg, id, buf, 8);
    return static_cast<uint32_t>(wcstoul(buf, nullptr, 16)) & 0x00FFFFFFu;
}

// Paints a swatch in its button's current color. Returns false if the control
// is not one of the swatches.
static bool DrawColorSwatch(HWND hDlg, const DRAWITEMSTRUCT& dis) noexcept {
    for (const ColorControl& c : kColorControls) {
        if (static_cast<UINT>(c.swatch) != dis.CtlID) continue;
        const uint32_t rgb = GetColorBtn(hDlg, c.btn);
        ::SetDCBrushColor(dis.hDC, RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF));
        ::FillRect(dis.hDC, &dis.rcItem, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
        // Mid-gray outline keeps colors close to the dialog background visible
        // in both light and dark mode.
        ::FrameRect(dis.hDC, &dis.rcItem, static_cast<HBRUSH>(::GetStockObject(GRAY_BRUSH)));
        return true;
    }
    return false;
}

static uint32_t PickColor(HWND hDlg, uint32_t current) noexcept {
    CHOOSECOLORW cc{};
    cc.lStructSize  = sizeof(cc);
    cc.hwndOwner    = hDlg;
    cc.lpCustColors = s_customColors;
    cc.rgbResult    = RGB((current >> 16) & 0xFF, (current >> 8) & 0xFF, current & 0xFF);
    cc.Flags        = CC_FULLOPEN | CC_RGBINIT;
    if (!::ChooseColorW(&cc)) return current;
    COLORREF r = cc.rgbResult;
    return (static_cast<uint32_t>(GetRValue(r)) << 16) |
           (static_cast<uint32_t>(GetGValue(r)) <<  8) |
            static_cast<uint32_t>(GetBValue(r));
}

// ── Populate / Read ───────────────────────────────────────────────────────────

static void PopulateDialog(HWND hDlg, const Settings& s) noexcept {

    // Update interval combobox
    {
        HWND h = ::GetDlgItem(hDlg, IDC_INTERVAL_COMBO);
        ::SendMessageW(h, CB_RESETCONTENT, 0, 0);
        int sel = 0;
        for (int i = 0; i < kIntervalCount; ++i) {
            ::SendMessageW(h, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kIntervalLabels[i]));
            if (kIntervalMs[i] <= s.updateIntervalMs) sel = i;
        }
        ::SendMessageW(h, CB_SETCURSEL, sel, 0);
    }

    // History duration combobox
    {
        HWND h = ::GetDlgItem(hDlg, IDC_HISTORY_COMBO);
        ::SendMessageW(h, CB_RESETCONTENT, 0, 0);
        int sel = 0;
        for (int i = 0; i < kHistoryCount; ++i) {
            ::SendMessageW(h, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kHistoryLabels[i]));
            if (kHistorySec[i] <= s.historySeconds) sel = i;
        }
        ::SendMessageW(h, CB_SETCURSEL, sel, 0);
    }

    ::CheckDlgButton(hDlg, IDC_AUTOSTART_CHECK,  s.startWithWindows ? BST_CHECKED : BST_UNCHECKED);
    ::CheckDlgButton(hDlg, IDC_PAUSE_LOCK_CHECK, s.pauseWhenLocked  ? BST_CHECKED : BST_UNCHECKED);

    // CPU width slider
    ::SendDlgItemMessageW(hDlg, IDC_CPU_WIDTH_SLIDER, TBM_SETRANGE, TRUE, MAKELONG(20, 400));
    ::SendDlgItemMessageW(hDlg, IDC_CPU_WIDTH_SLIDER, TBM_SETPOS,   TRUE, s.cpuWidthLogical);
    { wchar_t b[16]; swprintf_s(b, L"%d px", s.cpuWidthLogical); ::SetDlgItemTextW(hDlg, IDC_CPU_WIDTH_STATIC, b); }

    // CPU colors
    SetColorBtn(hDlg, IDC_CPU_COLOR_BTN, s.cpuColor);
    ::CheckDlgButton(hDlg, IDC_CPU_GRADIENT_CHECK, s.cpuGradient ? BST_CHECKED : BST_UNCHECKED);
    // Gradient color buttons are not shown; gradient is auto-derived from the main color
    ::ShowWindow(::GetDlgItem(hDlg, IDC_CPU_GC0_BTN), SW_HIDE);
    ::ShowWindow(::GetDlgItem(hDlg, IDC_CPU_GC1_BTN), SW_HIDE);
    ::ShowWindow(::GetDlgItem(hDlg, IDC_CPU_GC2_BTN), SW_HIDE);
    ::ShowWindow(::GetDlgItem(hDlg, IDC_CPU_GC3_BTN), SW_HIDE);

    // RAM width slider
    ::SendDlgItemMessageW(hDlg, IDC_RAM_WIDTH_SLIDER, TBM_SETRANGE, TRUE, MAKELONG(20, 400));
    ::SendDlgItemMessageW(hDlg, IDC_RAM_WIDTH_SLIDER, TBM_SETPOS,   TRUE, s.ramWidthLogical);
    { wchar_t b[16]; swprintf_s(b, L"%d px", s.ramWidthLogical); ::SetDlgItemTextW(hDlg, IDC_RAM_WIDTH_STATIC, b); }

    // RAM colors
    SetColorBtn(hDlg, IDC_RAM_COLOR_BTN, s.ramColor);
    SetColorBtn(hDlg, IDC_PF_COLOR_BTN,       s.pagesReadColor);
    SetColorBtn(hDlg, IDC_PF_WRITE_COLOR_BTN, s.pagesWrittenColor);
    ::CheckDlgButton(hDlg, IDC_PF_READ_CHECK,  s.showPagesRead    ? BST_CHECKED : BST_UNCHECKED);
    ::CheckDlgButton(hDlg, IDC_PF_WRITE_CHECK, s.showPagesWritten ? BST_CHECKED : BST_UNCHECKED);
    ::CheckDlgButton(hDlg, IDC_RAM_GRADIENT_CHECK, s.ramGradient ? BST_CHECKED : BST_UNCHECKED);
    // Gradient color buttons are not shown; gradient is auto-derived from the main color
    ::ShowWindow(::GetDlgItem(hDlg, IDC_RAM_GC0_BTN), SW_HIDE);
    ::ShowWindow(::GetDlgItem(hDlg, IDC_RAM_GC1_BTN), SW_HIDE);
    ::ShowWindow(::GetDlgItem(hDlg, IDC_RAM_GC2_BTN), SW_HIDE);
    ::ShowWindow(::GetDlgItem(hDlg, IDC_RAM_GC3_BTN), SW_HIDE);

    // Fill alpha slider (0-100 ≙ 0.0-1.0)
    ::SendDlgItemMessageW(hDlg, IDC_FILL_ALPHA_SLIDER, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
    int aPos = static_cast<int>(s.fillAlpha * 100.f + 0.5f);
    ::SendDlgItemMessageW(hDlg, IDC_FILL_ALPHA_SLIDER, TBM_SETPOS, TRUE, aPos);
    { wchar_t b[8]; swprintf_s(b, L"%d%%", aPos); ::SetDlgItemTextW(hDlg, IDC_FILL_ALPHA_STATIC, b); }

    ::CheckDlgButton(hDlg, IDC_STACKED_CHECK, s.stackedLayout ? BST_CHECKED : BST_UNCHECKED);
    ::CheckDlgButton(hDlg, IDC_SMOOTH_CHECK,  s.smoothGraph   ? BST_CHECKED : BST_UNCHECKED);
    ::SetDlgItemInt(hDlg, IDC_GRAPH_GAP_EDIT, static_cast<UINT>(s.graphGapLogical), FALSE);

    // Labels
    ::CheckDlgButton(hDlg, IDC_SHOW_LABEL_CHECK, s.showLabel ? BST_CHECKED : BST_UNCHECKED);
    ::SetDlgItemInt(hDlg, IDC_LABEL_FONTSIZE_EDIT, static_cast<UINT>(s.labelFontSize), FALSE);
    {
        static const wchar_t* kPosNames[] = { L"Top Left", L"Top Right", L"Bottom Left", L"Bottom Right" };
        HWND hPos = ::GetDlgItem(hDlg, IDC_LABEL_POS_COMBO);
        ::SendMessageW(hPos, CB_RESETCONTENT, 0, 0);
        for (int i = 0; i < 4; ++i)
            ::SendMessageW(hPos, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kPosNames[i]));
        ::SendMessageW(hPos, CB_SETCURSEL, std::clamp(s.labelPosition, 0, 3), 0);
    }
    SetColorBtn(hDlg, IDC_LABEL_COLOR_BTN, s.labelColor);

    // Taskbar offsets
    ::SetDlgItemInt(hDlg, IDC_OFFSET_R_EDIT, static_cast<UINT>(s.offsetRight), FALSE);
    ::SetDlgItemInt(hDlg, IDC_OFFSET_L_EDIT, static_cast<UINT>(s.offsetLeft),  FALSE);
}

static void ReadDialog(HWND hDlg, Settings& s) noexcept {
    {
        int i = static_cast<int>(::SendDlgItemMessageW(hDlg, IDC_INTERVAL_COMBO, CB_GETCURSEL, 0, 0));
        if (i >= 0 && i < kIntervalCount) s.updateIntervalMs = kIntervalMs[i];
    }
    {
        int i = static_cast<int>(::SendDlgItemMessageW(hDlg, IDC_HISTORY_COMBO, CB_GETCURSEL, 0, 0));
        if (i >= 0 && i < kHistoryCount) s.historySeconds = kHistorySec[i];
    }

    s.startWithWindows = ::IsDlgButtonChecked(hDlg, IDC_AUTOSTART_CHECK)  == BST_CHECKED;
    s.pauseWhenLocked  = ::IsDlgButtonChecked(hDlg, IDC_PAUSE_LOCK_CHECK) == BST_CHECKED;

    s.cpuWidthLogical = std::clamp(
        static_cast<int>(::SendDlgItemMessageW(hDlg, IDC_CPU_WIDTH_SLIDER, TBM_GETPOS, 0, 0)), 20, 400);
    s.cpuColor    = GetColorBtn(hDlg, IDC_CPU_COLOR_BTN);
    s.cpuGradient = ::IsDlgButtonChecked(hDlg, IDC_CPU_GRADIENT_CHECK) == BST_CHECKED;

    s.ramWidthLogical = std::clamp(
        static_cast<int>(::SendDlgItemMessageW(hDlg, IDC_RAM_WIDTH_SLIDER, TBM_GETPOS, 0, 0)), 20, 400);
    s.ramColor       = GetColorBtn(hDlg, IDC_RAM_COLOR_BTN);
    s.pagesReadColor    = GetColorBtn(hDlg, IDC_PF_COLOR_BTN);
    s.pagesWrittenColor = GetColorBtn(hDlg, IDC_PF_WRITE_COLOR_BTN);
    s.showPagesRead     = ::IsDlgButtonChecked(hDlg, IDC_PF_READ_CHECK)  == BST_CHECKED;
    s.showPagesWritten  = ::IsDlgButtonChecked(hDlg, IDC_PF_WRITE_CHECK) == BST_CHECKED;
    s.ramGradient    = ::IsDlgButtonChecked(hDlg, IDC_RAM_GRADIENT_CHECK) == BST_CHECKED;

    {
        int v = static_cast<int>(::SendDlgItemMessageW(hDlg, IDC_FILL_ALPHA_SLIDER, TBM_GETPOS, 0, 0));
        s.fillAlpha = std::clamp(v / 100.f, 0.f, 1.f);
    }
    s.stackedLayout = ::IsDlgButtonChecked(hDlg, IDC_STACKED_CHECK) == BST_CHECKED;
    s.smoothGraph   = ::IsDlgButtonChecked(hDlg, IDC_SMOOTH_CHECK)  == BST_CHECKED;
    {
        BOOL okGap{};
        int g = static_cast<int>(::GetDlgItemInt(hDlg, IDC_GRAPH_GAP_EDIT, &okGap, FALSE));
        if (okGap) s.graphGapLogical = std::clamp(g, 0, 40);
    }

    s.showLabel     = ::IsDlgButtonChecked(hDlg, IDC_SHOW_LABEL_CHECK) == BST_CHECKED;
    s.labelFontSize = std::clamp(
        static_cast<int>(::GetDlgItemInt(hDlg, IDC_LABEL_FONTSIZE_EDIT, nullptr, FALSE)), 6, 24);
    {
        int i = static_cast<int>(::SendDlgItemMessageW(hDlg, IDC_LABEL_POS_COMBO, CB_GETCURSEL, 0, 0));
        s.labelPosition = (i >= 0 && i < 4) ? i : 0;
    }
    s.labelColor = GetColorBtn(hDlg, IDC_LABEL_COLOR_BTN);

    BOOL ok1{}, ok2{};
    int r = static_cast<int>(::GetDlgItemInt(hDlg, IDC_OFFSET_R_EDIT, &ok1, FALSE));
    int l = static_cast<int>(::GetDlgItemInt(hDlg, IDC_OFFSET_L_EDIT, &ok2, FALSE));
    if (ok1) s.offsetRight = std::clamp(r, 0, 400);
    if (ok2) s.offsetLeft  = std::clamp(l, 0, 400);
}

// ── Dialog procedure ──────────────────────────────────────────────────────────

static INT_PTR CALLBACK SettingsDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {

    case WM_INITDIALOG:
        DarkMode::Apply(hDlg);
        if (s_dlgSettings) PopulateDialog(hDlg, *s_dlgSettings);
        return TRUE;

    // Dark mode needs both halves: SetWindowTheme for the themed control parts
    // (in DarkMode::Apply) and these for every surface GDI still paints itself.
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        if (INT_PTR r = DarkMode::HandleCtlColor(msg, wParam)) return r;
        break;

    case WM_DRAWITEM:
        if (DrawColorSwatch(hDlg, *reinterpret_cast<const DRAWITEMSTRUCT*>(lParam))) return TRUE;
        break;

    case WM_HSCROLL: {
        HWND hSlider = reinterpret_cast<HWND>(lParam);
        if (hSlider == ::GetDlgItem(hDlg, IDC_CPU_WIDTH_SLIDER)) {
            int v = static_cast<int>(::SendMessageW(hSlider, TBM_GETPOS, 0, 0));
            wchar_t b[16]; swprintf_s(b, L"%d px", v);
            ::SetDlgItemTextW(hDlg, IDC_CPU_WIDTH_STATIC, b);
        } else if (hSlider == ::GetDlgItem(hDlg, IDC_RAM_WIDTH_SLIDER)) {
            int v = static_cast<int>(::SendMessageW(hSlider, TBM_GETPOS, 0, 0));
            wchar_t b[16]; swprintf_s(b, L"%d px", v);
            ::SetDlgItemTextW(hDlg, IDC_RAM_WIDTH_STATIC, b);
        } else if (hSlider == ::GetDlgItem(hDlg, IDC_FILL_ALPHA_SLIDER)) {
            int v = static_cast<int>(::SendMessageW(hSlider, TBM_GETPOS, 0, 0));
            wchar_t b[8]; swprintf_s(b, L"%d%%", v);
            ::SetDlgItemTextW(hDlg, IDC_FILL_ALPHA_STATIC, b);
        }
        return TRUE;
    }

    case WM_COMMAND:
        switch (LOWORD(wParam)) {

        case IDC_OK_BTN:
            if (s_dlgSettings) ReadDialog(hDlg, *s_dlgSettings);
            ::EndDialog(hDlg, IDOK);
            return TRUE;

        case IDC_APPLY_BTN:
            if (s_dlgSettings) {
                ReadDialog(hDlg, *s_dlgSettings);
                // Notify the owner window to apply settings live
                if (s_hwndParent) ::PostMessageW(s_hwndParent, WM_USER + 2, 0, 0);
            }
            return TRUE;

        case IDC_CANCEL_BTN:
            ::EndDialog(hDlg, IDCANCEL);
            return TRUE;

        // ── Color picker buttons ──────────────────────────────────────────
        case IDC_CPU_COLOR_BTN: {
            uint32_t c = PickColor(hDlg, GetColorBtn(hDlg, IDC_CPU_COLOR_BTN));
            SetColorBtn(hDlg, IDC_CPU_COLOR_BTN, c);
            return TRUE;
        }
        case IDC_RAM_COLOR_BTN: {
            uint32_t c = PickColor(hDlg, GetColorBtn(hDlg, IDC_RAM_COLOR_BTN));
            SetColorBtn(hDlg, IDC_RAM_COLOR_BTN, c);
            return TRUE;
        }
        case IDC_PF_COLOR_BTN: {
            uint32_t c = PickColor(hDlg, GetColorBtn(hDlg, IDC_PF_COLOR_BTN));
            SetColorBtn(hDlg, IDC_PF_COLOR_BTN, c);
            return TRUE;
        }
        case IDC_PF_WRITE_COLOR_BTN: {
            uint32_t c = PickColor(hDlg, GetColorBtn(hDlg, IDC_PF_WRITE_COLOR_BTN));
            SetColorBtn(hDlg, IDC_PF_WRITE_COLOR_BTN, c);
            return TRUE;
        }
        case IDC_LABEL_COLOR_BTN: {
            uint32_t c = PickColor(hDlg, GetColorBtn(hDlg, IDC_LABEL_COLOR_BTN));
            SetColorBtn(hDlg, IDC_LABEL_COLOR_BTN, c);
            return TRUE;
        }

        }
        break;
    }
    return FALSE;
}

bool ShowSettingsDialog(HWND hwndParent, Settings& s) noexcept {
    s_dlgSettings = &s;
    s_hwndParent  = hwndParent;
    INT_PTR res = ::DialogBoxParamW(
        ::GetModuleHandleW(nullptr),
        MAKEINTRESOURCEW(IDD_SETTINGS),
        hwndParent,
        SettingsDlgProc,
        0);
    s_dlgSettings = nullptr;
    s_hwndParent  = nullptr;
    return res == IDOK;
}
