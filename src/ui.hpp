// Native owner-drawn controls shared by the main window and settings.
#pragma once
#include "process.hpp"
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
namespace svm {
constexpr COLORREF bg = RGB(23, 28, 36), panel = RGB(34, 41, 52), field = RGB(16, 20, 25),
                   fg = RGB(219, 228, 240), muted = RGB(158, 174, 197), accent = RGB(99, 221, 185),
                   danger = RGB(255, 136, 146);
inline HBRUSH back, editor;
inline HFONT font, heavy, smallFont, compactFont;
inline COLORREF rgb(unsigned n) { return RGB(n >> 16, n >> 8 & 255, n & 255); }
constexpr unsigned swatches[] = {0x63ddb9, 0x93d97d, 0xc0d987, 0xf5cd78, 0xf6a26b, 0xf48788,
                                 0xe68ebb, 0xc2a0f4, 0x9caaff, 0x78bafb, 0x6ad4e4, 0xaabbd0};
inline wstring hex(unsigned c) {
    wchar_t buf[12];
    swprintf_s(buf, 12, L"#%06X", c);
    return buf;
}
inline bool manager = false;
inline void iconShape(HDC dc, int id, COLORREF color, RECT r) {
    int x = r.right / 2, y = r.bottom / 2;
    auto brush = CreateSolidBrush(color);
    auto pen = CreatePen(PS_SOLID, 2, color);
    auto b = SelectObject(dc, brush), p = SelectObject(dc, pen);
    if (id == 100) {
        POINT pts[] = {{x - 3, y - 5}, {x + 5, y}, {x - 3, y + 5}};
        Polygon(dc, pts, 3);
    }
    if (id == 101)
        Rectangle(dc, x - 4, y - 4, x + 5, y + 5);
    if (id == 102) {
        Arc(dc, x - 6, y - 6, x + 6, y + 6, x + 5, y - 4, x + 6, y + 2);
        POINT pts[] = {{x + 4, y - 7}, {x + 5, y - 2}, {x, y - 2}};
        Polygon(dc, pts, 3);
    }
    SelectObject(dc, b);
    SelectObject(dc, p);
    DeleteObject(pen);
    DeleteObject(brush);
}
// Supersample only on button paints. No permanent bitmap or animation.
inline void processIcon(HDC dc, int id, COLORREF color, RECT r) {
    auto mem = CreateCompatibleDC(dc);
    auto bmp = CreateCompatibleBitmap(dc, r.right * 4, r.bottom * 4);
    if (mem && bmp) {
        auto old = SelectObject(mem, bmp);
        SetMapMode(mem, MM_ANISOTROPIC);
        SetWindowExtEx(mem, 1, 1, nullptr);
        SetViewportExtEx(mem, 4, 4, nullptr);
        SetDCBrushColor(mem, GetPixel(dc, 1, 1));
        FillRect(mem, &r, (HBRUSH)GetStockObject(DC_BRUSH));
        iconShape(mem, id, color, r);
        SetMapMode(mem, MM_TEXT);
        auto mode = SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        StretchBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, r.right * 4, r.bottom * 4, SRCCOPY);
        SetStretchBltMode(dc, mode);
        SelectObject(mem, old);
    } else
        iconShape(dc, id, color, r);
    DeleteObject(bmp);
    DeleteDC(mem);
}
inline const wchar_t *families[] = {
    L"Iosevka Fixed SS03", L"Consolas",           L"Iosevka Fixed", L"JetBrains Mono NL",
    L"Iosevka Fixed SS08", L"Iosevka Fixed SS04", L"Hack",          L"Cascadia Mono",
    L"DejaVu Sans Mono",   L"Courier New",        L"Lucida Console"};
inline vector<wstring> installed;
inline int CALLBACK foundFont(const LOGFONTW *lf, const TEXTMETRICW *, DWORD, LPARAM ctx) {
    auto &list = *reinterpret_cast<vector<wstring> *>(ctx);
    if (lf->lfFaceName[0] != '@')
        list.emplace_back(lf->lfFaceName);
    return 1;
}
inline void fonts() {
    auto dc = GetDC(nullptr);
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    vector<wstring> all;
    EnumFontFamiliesExW(dc, &lf, foundFont, (LPARAM)&all, 0);
    ReleaseDC(nullptr, dc);
    auto normalized = [](wstring s) {
        s.erase(std::remove(s.begin(), s.end(), L' '), s.end());
        for (auto &c : s)
            c = towlower(c);
        return s;
    };
    for (auto name : families)
        for (auto &f : all)
            if (normalized(name) == normalized(f)) {
                installed.push_back(f);
                break;
            }
    if (installed.empty())
        installed.emplace_back(L"Consolas");
}
inline int faceIndex() {
    for (int i = 0; i < int(installed.size()); i++)
        if (!_wcsicmp(installed[i].c_str(), prefs.face.c_str()))
            return i;
    for (int i = 0; i < int(installed.size()); i++)
        if (installed[i] == L"Consolas")
            return i;
    return 0;
}
inline HWND mainWindow, options, output, input, findBox;
inline vector<Profile> profiles;
inline bool minimized = false;
inline int active = -1;
inline void paint(HDC dc, RECT r, COLORREF color) {
    SetDCBrushColor(dc, color);
    FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}
inline wstring value(HWND w) {
    wstring s(GetWindowTextLengthW(w) + 1, 0);
    s.resize(GetWindowTextW(w, s.data(), int(s.size())));
    return s;
}
inline HWND control(HWND parent, const wchar_t *type, const wchar_t *label, int id, int x, int y,
                    int w, int h, DWORD style) {
    HWND c = CreateWindowExW(0, type, label, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent,
                             (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, FALSE);
    return c;
}
inline HWND button(HWND p, const wchar_t *s, int id, int x, int y, int w, int h = 32) {
    return control(p, L"BUTTON", s, id, x, y, w, h, BS_OWNERDRAW | WS_TABSTOP);
}
inline HWND edit(HWND p, int id, int x, int y, int w) {
    HWND e = control(p, L"EDIT", L"", id, x, y, w, 25, ES_AUTOHSCROLL | WS_TABSTOP | WS_BORDER);
    SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(6, 6));
    return e;
}
inline void label(HWND p, const wchar_t *s, int x, int y, int w, int id = -1) {
    control(p, L"STATIC", s, id, x, y, w, 22,
            SS_CENTERIMAGE | SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS);
}
// Keep native dropdown navigation and accessibility. Paint only the
// collapsed field ourselves so the selected text and arrow stay dark.
inline LRESULT CALLBACK comboFrame(HWND w, UINT m, WPARAM a, LPARAM b, UINT_PTR, DWORD_PTR) {
    if (m != WM_PAINT && m != WM_PRINTCLIENT)
        return DefSubclassProc(w, m, a, b);
    PAINTSTRUCT ps{};
    auto dc = m == WM_PAINT ? BeginPaint(w, &ps) : HDC(a);
    RECT r;
    GetClientRect(w, &r);
    bool focus = GetFocus() == w;
    paint(dc, r, focus ? accent : RGB(62, 74, 89));
    InflateRect(&r, -1, -1);
    paint(dc, r, field);
    auto old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, IsWindowEnabled(w) ? fg : muted);
    auto label = value(w);
    r.left += 6;
    r.right -= 24;
    DrawTextW(dc, label.c_str(), -1, &r,
              DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    auto x = r.right + 11, y = r.bottom / 2;
    auto pen = CreatePen(PS_SOLID, 1, muted);
    auto saved = SelectObject(dc, pen);
    MoveToEx(dc, x - 4, y - 2, nullptr);
    LineTo(dc, x, y + 2);
    LineTo(dc, x + 5, y - 3);
    SelectObject(dc, saved);
    DeleteObject(pen);
    SelectObject(dc, old);
    if (m == WM_PAINT)
        EndPaint(w, &ps);
    return 0;
}
inline HWND combo(HWND p, int id, int x, int y, int w,
                  std::initializer_list<const wchar_t *> choices) {
    HWND box =
        control(p, L"COMBOBOX", L"", id, x, y, w, 240, WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL);
    SetWindowSubclass(box, comboFrame, 1, 0);
    for (auto c : choices)
        SendMessageW(box, CB_ADDSTRING, 0, (LPARAM)c);
    return box;
}
inline LRESULT colors(UINT msg, WPARAM wp) {
    bool box = msg != WM_CTLCOLORSTATIC;
    SetTextColor((HDC)wp, box ? fg : muted);
    SetBkColor((HDC)wp, box ? field : bg);
    return (LRESULT)(box ? editor : back);
}
inline void drawButton(DRAWITEMSTRUCT &d, bool chosen = false, COLORREF dot = 0,
                       bool unread = false) {
    HDC dc = d.hDC;
    RECT r = d.rcItem;
    auto s = value(d.hwndItem);
    bool toggle = (d.CtlID >= 230 && d.CtlID <= 249) || (d.CtlID >= 270 && d.CtlID < 290) ||
                  (d.CtlID >= 300 && d.CtlID < 364);
    bool on = toggle && GetWindowLongPtrW(d.hwndItem, GWLP_USERDATA);
    bool primary = d.CtlID == IDOK || d.CtlID == 100;
    bool disabled = d.itemState & ODS_DISABLED;
    COLORREF fill = disabled  ? RGB(28, 34, 43)
                    : primary ? accent
                    : chosen  ? RGB(45, 64, 76)
                              : panel;
    if (d.itemState & ODS_SELECTED)
        fill = RGB(72, 96, 110);
    if (d.CtlID >= 224 && d.CtlID <= 226 && GetWindowLongPtrW(d.hwndItem, GWLP_USERDATA))
        fill = RGB(42, 91, 83);
    paint(dc, r, fill);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, (primary || chosen) ? heavy : font);
    SetTextColor(dc, disabled                           ? RGB(153, 165, 182)
                     : primary                          ? field
                     : on && d.CtlID >= 300             ? field
                     : d.CtlID == 101 || d.CtlID == 124 ? danger
                                                        : fg);
    if (d.CtlID >= 100 && d.CtlID <= 102) {
        processIcon(dc, d.CtlID, GetTextColor(dc), r);
        return;
    }
    if (d.CtlID >= 400 && d.CtlID < 412) {
        InflateRect(&r, -2, -2);
        paint(dc, r, rgb(swatches[d.CtlID - 400]));
        if (on || GetWindowLongPtrW(d.hwndItem, GWLP_USERDATA)) {
            InflateRect(&r, -5, -5);
            paint(dc, r, field);
        }
        return;
    }
    if (d.CtlID >= 300 && d.CtlID < 364) {
        toggle = false;
        if (on)
            paint(dc, r, accent);
    }
    if (d.CtlID == 122 || d.CtlID == 123 || d.CtlID == 124)
        paint(dc, r, d.CtlID == 124 && (d.itemState & ODS_SELECTED) ? danger : bg);
    if (d.CtlID >= 103 && d.CtlID <= 119)
        SelectObject(dc, smallFont);
    if (chosen || unread)
        paint(dc, {0, r.bottom - 3, r.right, r.bottom},
              chosen ? rgb(profiles[d.CtlID - 500].color) : RGB(245, 193, 111));
    if (dot) {
        paint(dc, {8, 10, 14, 16}, dot);
        r.left += 19;
        r.right -= 4;
    }
    if (toggle) {
        int y = r.bottom / 2 - 8;
        paint(dc, {8, y, 24, y + 16}, on ? accent : muted);
        if (!on)
            paint(dc, {9, y + 1, 23, y + 15}, field);
        else {
            auto pen = CreatePen(PS_SOLID, 2, field);
            auto old = SelectObject(dc, pen);
            MoveToEx(dc, 11, y + 8, nullptr);
            LineTo(dc, 15, y + 12);
            LineTo(dc, 22, y + 4);
            SelectObject(dc, old);
            DeleteObject(pen);
        }
        r.left += 32;
    }
    DrawTextW(dc, s.c_str(), -1, &r,
              DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX |
                  ((dot || toggle) ? DT_LEFT : DT_CENTER));
    if (d.itemState & ODS_FOCUS) {
        InflateRect(&r, -3, -3);
        DrawFocusRect(dc, &r);
    }
}
inline HWND opt(int id) { return GetDlgItem(options, id); }
inline void setChoice(int id, int index) { SendMessageW(opt(id), CB_SETCURSEL, index, 0); }
inline int choice(int id) { return int(SendMessageW(opt(id), CB_GETCURSEL, 0, 0)); }
inline bool checked(int id) { return GetWindowLongPtrW(opt(id), GWLP_USERDATA) != 0; }
inline void check(int id, bool on) {
    SetWindowLongPtrW(opt(id), GWLP_USERDATA, on);
    InvalidateRect(opt(id), nullptr, TRUE);
}
inline void warn(HWND w, const wstring &s) {
    MessageBoxW(w, s.c_str(), L"Script Console Manager", MB_ICONWARNING);
}
inline int editing = -1;
inline bool running(int index);
inline void commitProfile(int index, const Profile &p, bool remove);
inline void browse(bool interpreter) {
    wchar_t buf[32768] = {};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = options;
    dialog.lpstrFile = buf;
    dialog.nMaxFile = 32768;
    dialog.lpstrFilter =
        interpreter ? L"Interpreter\0*.exe\0\0"
                    : L"Scripts and programs\0*.py;*.pyw;*.exe;*.bat;*.cmd\0All files\0*.*\0\0";
    dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_FILEMUSTEXIST;
    if (GetOpenFileNameW(&dialog)) {
        SetWindowTextW(opt(interpreter ? 205 : 202), buf);
        if (!interpreter) {
            fs::path file(buf);
            if (value(opt(201)).empty())
                SetWindowTextW(opt(201), file.stem().c_str());
            if (!_wcsicmp(file.extension().c_str(), L".exe"))
                setChoice(211, Program);
            else if (!_wcsicmp(file.extension().c_str(), L".bat") ||
                     !_wcsicmp(file.extension().c_str(), L".cmd"))
                setChoice(211, Cmd);
            else
                setChoice(211, Python);
            SendMessageW(options, WM_COMMAND, MAKEWPARAM(211, CBN_SELCHANGE), 0);
        }
    }
}
inline int cpuPage = 0;
inline DWORD_PTR allowed = 0;
inline vector<int> processors;
inline void cores() {
    for (int i = 0; i < 64; i++)
        ShowWindow(opt(300 + i), SW_HIDE);
    for (int i = cpuPage * 16; i < std::min(int(processors.size()), cpuPage * 16 + 16); i++)
        ShowWindow(opt(300 + processors[i]), SW_SHOWNA);
    ShowWindow(opt(222), processors.size() > 16 ? SW_SHOWNA : SW_HIDE);
}
inline int number(int id) {
    auto s = value(opt(id));
    if (s.empty() || s.size() > 9 || s.find_first_not_of(L"0123456789") != s.npos)
        return -1;
    return _wtoi(s.c_str());
}
inline void fieldValue(int id, int x, int y, int width, const wstring &s) {
    SetWindowTextW(edit(options, id, x, y, width), s.c_str());
}
inline void swatch() {
    auto s = value(opt(213));
    for (int i = 0; i < 12; i++)
        check(400 + i, _wcsicmp(hex(swatches[i]).c_str(), s.c_str()) == 0);
}
inline void toggle(int id, int x, int y, int width, const wchar_t *name, bool on) {
    button(options, name, id, x, y, width, 29);
    check(id, on);
}
inline void selectBox(int id, int x, int y, int width, const wchar_t *name, int index,
                      std::initializer_list<const wchar_t *> choices) {
    label(options, name, x, y, width);
    combo(options, id, x, y + 24, width, choices);
    setChoice(id, index);
}
inline void fieldRow(int id, int x, int y, int width, const wchar_t *title, int n, int box = 91) {
    label(options, title, x, y, width - box - 4);
    fieldValue(id, x + width - box, y, box, to_wstring(n));
}
inline void budget(int id, int y, int n) {
    label(options, L"History memory budget (KiB)", 20, y, 208);
    int index = 6;
    for (int i = 0; i < 6; i++)
        if (n == (128 << i))
            index = i;
    combo(options, 291, 231, y, 227,
          {L"Minimal  ·  128", L"Small  ·  256", L"Medium  ·  512", L"Large  ·  1,024",
           L"High  ·  2,048", L"Very high  ·  4,096", L"Custom"});
    setChoice(291, index);
    fieldValue(id, 468, y, 88, to_wstring(n));
    EnableWindow(opt(id), index == 6);
    label(options, L"", 570, y, 210, 292);
    SetWindowTextW(opt(292), (to_wstring(n * 16) + L" lines maximum").c_str());
}
inline void relevance() {
    int launcher = choice(211);
    EnableWindow(opt(214), launcher == Python);
    for (int id : {205, 221})
        EnableWindow(opt(id), launcher == Python);
    SetWindowTextW(opt(295), launcher == Cmd       ? L"Batch file"
                             : launcher == Program ? L"Executable"
                                                   : L"Python script");
    SetWindowTextW(opt(296), launcher == Cmd ? L"Args / command" : L"Arguments");
    SetWindowTextW(opt(297),
                   launcher == Cmd
                       ? L"Leave Batch file empty to run Arguments as a trusted CMD command."
                       : L"Changes to a running profile apply on its next launch.");
    for (int id : {208, 291, 233})
        EnableWindow(opt(id), choice(216) != Discard && (id != 208 || choice(291) == 6));
}
inline int page = 0, building = 0;
inline void markPage(int index) {
    for (auto c = GetWindow(options, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT))
        if (!GetPropW(c, L"Panel"))
            SetPropW(c, L"Panel", (HANDLE)(INT_PTR)(index + 1));
}
inline void showPage(int index) {
    page = index;
    for (auto c = GetWindow(options, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
        auto n = (INT_PTR)GetPropW(c, L"Panel");
        if (n)
            ShowWindow(c, n == page + 1 ? SW_SHOWNA : SW_HIDE);
    }
    if (!manager && !page) {
        cores();
        relevance();
    }

    for (int i = 0; i < (manager ? 3 : 2); i++)
        check(224 + i, i == page);
    RedrawWindow(options, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
inline void footer() {
    button(options, manager ? L"General" : L"Profile", 224, 20, 13, 150);
    button(options, manager ? L"Output" : L"Advanced", 225, 176, 13, 150);
    if (manager)
        button(options, L"Statistics", 226, 332, 13, 150);
    else {
        button(options, L"Remove profile", 220, 20, 521, 146);
        EnableWindow(opt(220), editing >= 0 && !running(editing));
    }
    button(options, L"Cancel", IDCANCEL, 563, 521, 105);
    button(options, L"Save", IDOK, 681, 521, 107);
    showPage(0);
}
inline void editorForm() {
    auto w = options;
    auto p = editing >= 0 ? profiles[editing] : prefs.defaults;
    label(w, L"Tab name", 20, 64, 126);
    fieldValue(201, 150, 64, 305, p.name);
    label(w, L"Launcher", 480, 64, 90);
    combo(w, 211, 570, 64, 218, {L"Python", L"Executable", L"CMD"});
    setChoice(211, p.launcher);
    auto row = [&](int id, int y, const wchar_t *title, const wstring &s, int pick, int lbl = -1) {
        label(w, title, 20, y, 129, lbl);
        fieldValue(id, 150, y, pick ? 538 : 638, s);
        if (pick)
            button(w, L"Browse", pick, 699, y, 89, 25);
    };
    row(202, 98, L"Script", p.path, 217, 295);
    row(203, 132, L"Arguments", p.args, 0, 296);
    row(205, 166, L"Interpreter", p.python, 221);
    selectBox(214, 20, 201, 170, L"Compatibility", p.ansi ? 0 : 1, {L"ANSI adapter", L"Direct"});
    selectBox(215, 204, 201, 170, L"Input", p.mode, {L"Disabled", L"Line", L"Single key"});
    selectBox(216, 388, 201, 185, L"Display", p.display,
              {L"Log history", L"Dashboard", L"Discard output"});
    selectBox(218, 587, 201, 201, L"Encoding", p.encoding,
              {L"Automatic", L"UTF-8", L"Windows code page"});
    toggle(230, 20, 260, 248, L"Start with manager", p.autostart);
    toggle(231, 280, 260, 248, L"Restart on failure", p.restart);
    toggle(233, 540, 260, 248, L"Highlight errors", p.highlight);
    budget(208, 302, p.history);
    label(w, L"Tab color", 20, 340, 115);
    for (int i = 0; i < 12; i++)
        button(w, L"", 400 + i, 125 + i * 33, 339, 30, 27);
    fieldValue(213, 530, 340, 93, hex(p.color));
    swatch();
    fieldRow(209, 636, 340, 152, L"Font (pt)", p.points, 62);
    label(w, L"CPU priority", 20, 377, 120);
    combo(w, 212, 150, 377, 172, {L"Idle", L"Below normal", L"Normal", L"Above normal", L"High"});
    setChoice(212, p.priority);
    label(w, L"Clear all CPUs to inherit the Windows default affinity.", 342, 377, 446);
    DWORD_PTR system = 0;
    GetProcessAffinityMask(GetCurrentProcess(), &allowed, &system);
    auto bits = wcstoull(p.affinity.c_str(), nullptr, 16);
    processors.clear();
    cpuPage = 0;
    for (int i = 0; i < 64; i++)
        if (allowed & (DWORD_PTR(1) << i)) {
            button(w, to_wstring(i).c_str(), 300 + i, 20 + int(processors.size() % 16) * 31, 416,
                   29, 28);
            processors.push_back(i);
            check(300 + i, bits & (DWORD_PTR(1) << i));
        }
    button(w, L">", 222, 518, 416, 34, 28);
    button(w, L"All", 223, 561, 416, 65, 28);
    button(w, L"Clear", 227, 632, 416, 70, 28);
    button(w, L"Invert", 228, 708, 416, 80, 28);
    label(w, L"", 20, 465, 766, 297);
    markPage(0);
    row(204, 66, L"Working folder", p.dir, 0);
    row(207, 106, L"Stop command", p.stop, 0);
    fieldRow(210, 20, 154, 362, L"Stop timeout (s)", p.grace);
    fieldRow(219, 425, 154, 363, L"Startup order (lowest first)", p.order);
    fieldRow(206, 20, 196, 362, L"Restart delay (seconds)", p.delay);
    fieldRow(229, 425, 196, 363, L"Maximum restart attempts", p.attempts);
    label(w, L"Delay doubles per failure. A stable minute resets the retry count.", 20, 234, 766);
    label(w, L"Environment overrides   ·   One NAME=value per line. Stored in plain text.", 20, 281,
          766);
    auto env = control(w, L"EDIT", p.environment.c_str(), 200, 20, 310, 768, 146,
                       ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP |
                           WS_BORDER);
    SendMessageW(env, EM_SETLIMITTEXT, 65535, 0);
    label(w, L"Leave the working folder blank to use the script directory.", 20, 471, 765);
    markPage(1);
    footer();
}
inline void managerForm() {
    auto w = options;
    toggle(240, 20, 66, 365, L"Start minimized", minimized);
    toggle(241, 423, 66, 365, L"Show input row when available", prefs.showInput);
    toggle(243, 20, 105, 365, L"Minimize to system tray", prefs.tray);
    toggle(270, 423, 105, 365, L"Unread tab indicators", prefs.indicators);
    selectBox(256, 20, 157, 365, L"Close button", prefs.close,
              {L"Ask before shutdown", L"Minimize", L"Shut down"});
    fieldRow(257, 423, 180, 365, L"Delay between starts (ms)", prefs.stagger);
    fieldRow(250, 20, 230, 365, L"Maximum tab rows (1–2)", prefs.rows);
    fieldRow(253, 423, 230, 365, L"Mouse wheel lines (1–20)", prefs.wheel);
    fieldRow(252, 20, 278, 365, L"Statistics refresh interval (s)", prefs.sample, 107);
    fieldRow(251, 423, 278, 365, L"Output batching (ms)", prefs.refresh, 107);
    label(w, L"Drag tabs to reorder. Equal startup orders follow the tab order.", 20, 340, 760);
    label(w,
          L"Position, size and active tab are remembered automatically. Use the tab menu to quit.",
          20, 373, 760);
    button(w, L"Open config folder", 260, 20, 427, 210);
    label(w, L"Edit config.toml with the manager closed.", 251, 432, 535);
    markPage(0);
    label(w, L"Output font", 20, 68, 124);
    auto f = combo(w, 258, 150, 68, 364, {});
    for (auto &name : installed)
        SendMessageW(f, CB_ADDSTRING, 0, (LPARAM)name.c_str());
    setChoice(258, faceIndex());
    toggle(271, 532, 66, 256, L"Bold", prefs.bold);
    selectBox(261, 20, 116, 363, L"Output background", prefs.shade,
              {L"Black  #000000", L"Near black  #080808", L"#0C0C0C", L"#101010", L"#141414",
               L"#181818", L"#1C1C1C", L"#202020", L"#242424", L"#282828", L"#2C2C2C", L"#303030"});
    selectBox(262, 423, 116, 365, L"ANSI palette", prefs.palette,
              {L"Classic", L"Vivid", L"Bright", L"High contrast"});
    selectBox(263, 20, 187, 363, L"Follow newest output", prefs.follow,
              {L"Smart follow", L"Always follow", L"Disabled"});
    toggle(242, 423, 207, 365, L"Case-sensitive search", prefs.caseSensitive);
    label(w, L"Defaults for new profiles", 20, 279, 411);
    budget(254, 318, prefs.defaults.history);
    fieldRow(255, 20, 362, 363, L"Font size (7–32 pt)", prefs.defaults.points);
    toggle(238, 20, 414, 363, L"Apply history to all on save", false);
    toggle(239, 423, 414, 365, L"Apply font size to all on save", false);
    label(w, L"Per-profile changes take effect on the next launch of each script.", 20, 469, 766);
    markPage(1);
    int i = 0;
    auto stat = [&](int id, const wchar_t *s, bool on) {
        toggle(id, i % 2 ? 423 : 20, 68 + int(i / 2) * 45, 365, s, on);
        i++;
    };
    stat(244, L"Private bytes", prefs.privateBytes);
    stat(245, L"Working set", prefs.working);
    stat(272, L"Private working set", prefs.privateWS);
    stat(273, L"Peak private bytes", prefs.peakPrivate);
    stat(274, L"Peak working set", prefs.peakWorking);
    stat(275, L"CPU usage (%)", prefs.cpu);
    stat(276, L"Cumulative CPU time", prefs.cpuTime);
    stat(246, L"Process uptime", prefs.uptime);
    stat(277, L"CPU priority", prefs.priority);
    stat(278, L"CPU affinity", prefs.affinity);
    stat(279, L"Total process I/O", prefs.io);
    stat(280, L"Restart count", prefs.restarts);
    stat(281, L"Last exit code", prefs.exitCode);
    stat(247, L"Input mode", prefs.mode);
    stat(248, L"Process ID", prefs.showPid);
    label(w, L"Only the selected process is sampled. Hover over the statistics for details.", 20,
          453, 760);
    markPage(2);
    footer();
}
inline void saveManager() {
    Preferences n = prefs;
    n.showInput = checked(241);
    n.caseSensitive = checked(242);
    n.tray = checked(243);
    n.privateBytes = checked(244);
    n.working = checked(245);
    n.uptime = checked(246);
    n.mode = checked(247);
    n.showPid = checked(248);
    n.indicators = checked(270);
    n.bold = checked(271);
    n.privateWS = checked(272);
    n.peakPrivate = checked(273);
    n.peakWorking = checked(274);
    n.cpu = checked(275);
    n.cpuTime = checked(276);
    n.priority = checked(277);
    n.affinity = checked(278);
    n.io = checked(279);
    n.restarts = checked(280);
    n.exitCode = checked(281);
    n.rows = number(250);
    n.refresh = number(251);
    n.sample = number(252);
    n.wheel = number(253);
    n.defaults.history = number(254);
    n.defaults.points = number(255);
    n.close = choice(256);
    n.stagger = number(257);
    if (choice(258) >= 0)
        n.face = installed[choice(258)];
    n.shade = choice(261);
    n.palette = choice(262);
    n.follow = choice(263);
    if (!n.valid())
        return warn(
            options,
            L"Check tab rows, mouse wheel, delays, intervals, font and history (16–65536 KiB).");
    auto copy = profiles;
    for (auto &p : copy) {
        if (checked(238))
            p.history = n.defaults.history;
        if (checked(239))
            p.points = n.defaults.points;
    }
    auto before = prefs;
    prefs = n;
    if (!save(settingsPath(), copy, checked(240))) {
        prefs = before;
        return warn(options, configError);
    }
    minimized = checked(240);
    profiles.swap(copy);
    DestroyWindow(options);
    SendMessageW(mainWindow, WM_APP + 50, 0, 0);
}
inline void saveOption(bool remove) {
    Profile p;
    int id = 201;
    for (auto dest : {&p.name, &p.path, &p.args, &p.dir, &p.python})
        *dest = value(opt(id++));
    p.stop = value(opt(207));
    p.history = number(208);
    p.points = number(209);
    p.grace = number(210);
    p.launcher = choice(211);
    p.mode = choice(215);
    p.display = choice(216);
    p.encoding = choice(218);
    p.priority = choice(212);
    p.autostart = checked(230);
    p.restart = checked(231);
    p.environment = value(opt(200));
    p.order = number(219);
    p.delay = number(206);
    p.attempts = number(229);
    p.highlight = checked(233);
    p.ansi = choice(214) == 0;
    DWORD_PTR bits = 0;
    for (int k = 0; k < 64; k++)
        if (checked(300 + k))
            bits |= DWORD_PTR(1) << k;
    if (bits) {
        std::wostringstream mask;
        mask << std::hex << bits;
        p.affinity = mask.str();
    }
    if (remove) {
        if (editing < 0 || running(editing) ||
            MessageBoxW(options, L"Remove this profile? The script file stays on disk.",
                        L"Remove profile", MB_YESNO | MB_DEFBUTTON2) != IDYES)
            return;
    } else {
        auto code = value(opt(213));
        if (!code.empty() && code.front() == '#')
            code.erase(0, 1);
        if (code.size() != 6 || code.find_first_not_of(L"0123456789abcdefABCDEF") != wstring::npos)
            return warn(options, L"Use six hex digits, e.g. #63DDB9.");
        p.color = wcstoul(code.c_str(), nullptr, 16);
        DWORD_PTR mask;
        if (!p.valid())
            return warn(options, L"Check name, absolute paths or CMD command, font (7–32), history "
                                 L"(16–65536 KiB), timeout (1–120 s), startup order, restart delay "
                                 L"(1–86400 s) and retries (0–100).");
        if (!p.mask(mask))
            return warn(options, L"Choose available CPUs or click Clear.");
        if (editing < 0 && profiles.size() >= 64)
            return warn(options, L"Maximum 64 profiles.");
    }
    auto copy = profiles;
    if (remove)
        copy.erase(copy.begin() + editing);
    else if (editing < 0)
        copy.push_back(p);
    else
        copy[editing] = p;
    if (!save(settingsPath(), copy, minimized))
        return warn(options, configError);
    profiles.swap(copy);
    DestroyWindow(options);
    commitProfile(editing, p, remove);
}
inline LRESULT CALLBACK settingsProc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_CREATE:
        options = w;
        building = true;
        if (manager)
            managerForm();
        else
            editorForm();
        building = false;
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        return colors(m, a);
    case WM_DRAWITEM:
        drawButton(*(DRAWITEMSTRUCT *)b);
        return TRUE;
    case WM_COMMAND: {
        int id = LOWORD(a);
        if (building)
            return 0;
        int budgetId = manager ? 254 : 208;
        if (id == budgetId && HIWORD(a) == EN_CHANGE) {
            auto n = number(id);
            if (opt(292))
                SetWindowTextW(opt(292), n >= 16 && n <= 65536
                                             ? (to_wstring(n * 16) + L" lines maximum").c_str()
                                             : L"Invalid budget");
        }
        if (HIWORD(a) == CBN_SELCHANGE) {
            if (id == 291) {
                int i = choice(291);
                if (i >= 0 && i < 6)
                    SetWindowTextW(opt(budgetId), to_wstring(128 << i).c_str());
                EnableWindow(opt(budgetId), i == 6);
            }
            if (!manager)
                relevance();
            return 0;
        }
        if (id == 213 && HIWORD(a) == EN_CHANGE)
            swatch();
        if (HIWORD(a) != BN_CLICKED)
            return 0;
        if (id == IDCANCEL)
            DestroyWindow(w);
        else if (id == IDOK) {
            if (manager)
                saveManager();
            else
                saveOption(false);
        } else if (id == 220)
            saveOption(true);
        else if (id == 217 || id == 221)
            browse(id == 221);
        else if (id == 222 && processors.size() > 16) {
            cpuPage = (cpuPage + 1) % int((processors.size() + 15) / 16);
            cores();
        } else if (id == 223 || id == 227 || id == 228) {
            for (int i : processors)
                check(300 + i, id == 223 || (id == 228 && !checked(300 + i)));
        } else if (id >= 224 && id <= 226)
            showPage(id - 224);
        else if (id == 260)
            ShellExecuteW(w, L"open", settingsPath().parent_path().c_str(), nullptr, nullptr,
                          SW_SHOW);
        else if ((id >= 270 && id < 290) || (id >= 230 && id <= 249) || (id >= 300 && id < 364))
            check(id, !checked(id));
        else if (id >= 400 && id < 412)
            SetWindowTextW(opt(213), hex(swatches[id - 400]).c_str());
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        options = nullptr;
        EnableWindow(mainWindow, TRUE);
        SetActiveWindow(mainWindow);
        return 0;
    }
    return DefWindowProcW(w, m, a, b);
}
inline void showSettings(int index) {
    if (options)
        return;
    editing = index;
    manager = index == -2;
    RECT r{0, 0, 808, 569};
    DWORD style = WS_CAPTION | WS_SYSMENU | WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN;
    AdjustWindowRect(&r, style, FALSE);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(mainWindow, MONITOR_DEFAULTTONEAREST), &mi);
    auto area = mi.rcWork;
    EnableWindow(mainWindow, FALSE);
    if (!CreateWindowW(L"SVM.Settings",
                       manager       ? L"Manager settings"
                       : editing < 0 ? L"Add script"
                                     : L"Edit script",
                       style, (area.right + area.left - 808) / 2,
                       std::max(area.top, (area.bottom + area.top - 605) / 2), r.right - r.left,
                       r.bottom - r.top, mainWindow, nullptr, GetModuleHandleW(nullptr), nullptr))
        EnableWindow(mainWindow, TRUE);
}
} // namespace svm
