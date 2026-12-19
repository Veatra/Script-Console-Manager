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
inline HFONT font, heavy, smallFont;
inline COLORREF rgb(unsigned n) { return RGB(n >> 16, n >> 8 & 255, n & 255); }
constexpr unsigned swatches[] = {0x63ddb9, 0x93d97d, 0xc0d987, 0xf5cd78, 0xf6a26b, 0xf48788,
                                 0xe68ebb, 0xc2a0f4, 0x9caaff, 0x78bafb, 0x6ad4e4, 0xaabbd0};
inline wstring hex(unsigned c) {
    wchar_t buf[12];
    swprintf_s(buf, 12, L"#%06X", c);
    return buf;
}
inline bool manager = false, advanced = false;
inline void processIcon(HDC dc, int id, COLORREF color, RECT r) {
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
inline HWND combo(HWND p, int id, int x, int y, int w,
                  std::initializer_list<const wchar_t *> choices) {
    HWND box =
        control(p, L"COMBOBOX", L"", id, x, y, w, 240, WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL);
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
    bool toggle = (d.CtlID >= 230 && d.CtlID <= 249) || (d.CtlID >= 300 && d.CtlID < 364);
    bool on = toggle && GetWindowLongPtrW(d.hwndItem, GWLP_USERDATA);
    bool primary = d.CtlID == IDOK || d.CtlID == 100;
    bool disabled = d.itemState & ODS_DISABLED;
    COLORREF fill = disabled  ? RGB(28, 34, 43)
                    : primary ? accent
                    : chosen  ? RGB(45, 64, 76)
                              : panel;
    if (d.itemState & ODS_SELECTED)
        fill = RGB(72, 96, 110);
    paint(dc, r, fill);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, (primary || chosen) ? heavy : font);
    SetTextColor(dc, disabled                           ? RGB(102, 116, 132)
                     : primary                          ? field
                     : on                               ? accent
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
            paint(dc, r, RGB(34, 77, 73));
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
        s = (on ? L"[x]  " : L"[ ]  ") + s;
        r.left += 8;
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
    MessageBoxW(w, s.c_str(), L"Script View Manager", MB_ICONWARNING);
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
    dialog.lpstrFilter = interpreter
                             ? L"Python executable\0*.exe\0\0"
                             : L"Scripts and programs\0*.py;*.pyw;*.exe\0All files\0*.*\0\0";
    dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_FILEMUSTEXIST;
    if (GetOpenFileNameW(&dialog)) {
        SetWindowTextW(opt(interpreter ? 205 : 202), buf);
        if (!interpreter) {
            fs::path file(buf);
            if (value(opt(201)).empty())
                SetWindowTextW(opt(201), file.stem().c_str());
            if (!_wcsicmp(file.extension().c_str(), L".exe"))
                setChoice(211, Program);
        }
    }
}
inline int cpuPage = 0;
inline DWORD_PTR allowed = 0;
inline void cores() {
    for (int i = 0; i < 64; i++)
        ShowWindow(opt(300 + i),
                   i / 16 == cpuPage && (allowed & (DWORD_PTR(1) << i)) ? SW_SHOW : SW_HIDE);
}
inline int number(int id) {
    auto s = value(opt(id));
    return s.size() > 7 || s.find_first_not_of(L"0123456789") != wstring::npos ? 0
                                                                               : _wtoi(s.c_str());
}
inline void fieldValue(int id, int x, int y, int w, const wstring &s) {
    SetWindowTextW(edit(options, id, x, y, w), s.c_str());
}
inline void heading(const wchar_t *name, int x, int y) {
    auto h = control(options, L"STATIC", name, -1, x, y, 360, 22, SS_LEFT | SS_CENTERIMAGE);
    SendMessageW(h, WM_SETFONT, (WPARAM)heavy, FALSE);
}
inline void footer(int y) {
    button(options, L"Cancel", IDCANCEL, 563, y, 105);
    button(options, L"Save", IDOK, 681, y, 107);
}
inline void swatch() {
    auto s = value(opt(213));
    for (int i = 0; i < 12; i++)
        check(400 + i, _wcsicmp(hex(swatches[i]).c_str(), s.c_str()) == 0);
}
inline void editorForm() {
    auto w = options;
    Profile p;
    if (editing >= 0)
        p = profiles[editing];
    else {
        p.history = prefs.history;
        p.points = prefs.points;
    }
    heading(L"Launch", 20, 12);
    label(w, L"Tab name", 20, 44, 110);
    fieldValue(201, 150, 44, 271, p.name);
    combo(w, 211, 438, 44, 350,
          {L"Python   /   Line input + ANSI", L"Python   /   Single-key controls",
           L"Python   /   Direct (no adapter)", L"Program   /   UTF-8 executable"});
    setChoice(211, p.mode);
    auto row = [&](int id, int y, const wchar_t *title, const wstring &s, bool pick) {
        label(w, title, 20, y, 128, id == 204 ? 226 : -1);
        fieldValue(id, 150, y, pick ? 538 : 638, s);
        if (pick)
            button(w, L"Browse", id == 202 ? 217 : 221, 699, y, 89, 25);
    };
    row(202, 78, L"Script or EXE", p.path, true);
    row(203, 112, L"Arguments", p.args, false);
    row(205, 146, L"Interpreter", p.python, true);
    const wchar_t *toggles[] = {L"Start with manager", L"Restart on failure", L"Dashboard clears",
                                L"Highlight errors",   L"Enable input",       L"ANSI adapter"};
    int i = 0;
    for (bool flag : {p.autostart, p.restart, p.dashboard, p.highlight, p.input, p.ansi}) {
        button(w, toggles[i], 230 + i, 20 + (i % 3) * 260, 186 + i / 3 * 36, 248, 30);
        check(230 + i, flag);
        ++i;
    }
    heading(L"Output", 20, 263);
    label(w, L"History limit", 20, 294, 110);
    fieldValue(208, 150, 294, 103, to_wstring(p.history * 1024));
    label(w, L"characters per tab (8,192 to 524,288)", 263, 294, 289);
    label(w, L"Font size (pt)", 578, 294, 110);
    fieldValue(209, 702, 294, 86, to_wstring(p.points));
    label(w, L"Tab color", 20, 330, 116);
    for (int j = 0; j < 12; j++)
        button(w, L"", 400 + j, 150 + j * 36, 329, 32, 28);
    label(w, L"Custom", 597, 330, 76);
    fieldValue(213, 677, 330, 111, hex(p.color));
    swatch();
    heading(L"Scheduling", 20, 370);
    label(w, L"CPU priority", 20, 400, 128);
    combo(w, 212, 150, 400, 184, {L"Idle", L"Below normal", L"Normal", L"Above normal", L"High"});
    setChoice(212, p.priority);
    label(w, L"Pick logical CPUs below or leave all unselected for automatic.", 351, 400, 437);
    label(w, L"CPU affinity", 20, 435, 118);
    DWORD_PTR system = 0;
    GetProcessAffinityMask(GetCurrentProcess(), &allowed, &system);
    auto bits = wcstoull(p.affinity.c_str(), nullptr, 16);
    cpuPage = 0;
    for (int k = 0; k < 64; k++) {
        button(w, to_wstring(k).c_str(), 300 + k, 150 + (k % 16) * 31, 434, 29, 26);
        check(300 + k, (bits & (DWORD_PTR(1) << k)) != 0);
    }
    cores();
    button(w, L">", 222, 648, 434, 34, 26);
    EnableWindow(opt(222), allowed > 65535);
    button(w, L"Auto", 223, 692, 434, 96, 26);
    button(w, L"+   Advanced", 224, 20, 477, 144, 28);
    label(w, L"Launch changes apply after restarting the script.", 184, 480, 598);
    row(204, 519, L"Working folder", p.dir, false);
    label(w, L"Stop command", 20, 555, 126, 227);
    fieldValue(207, 150, 555, 325, p.stop);
    label(w, L"Stop timeout (s)", 528, 555, 150, 228);
    fieldValue(210, 702, 555, 86, to_wstring(p.grace));
    label(w,
          L"Blank folder uses the script directory. Blank stop sends a Python interrupt or closes "
          L"direct input.",
          20, 586, 763, 225);
    for (int id : {204, 207, 210, 225, 226, 227, 228})
        ShowWindow(opt(id), SW_HIDE);
    button(w, L"Remove profile", 220, 20, 521, 146);
    EnableWindow(opt(220), editing >= 0 && !running(editing));
    footer(521);
}
inline void toggleAdvanced() {
    advanced = !advanced;
    SetWindowTextW(opt(224), advanced ? L"-   Advanced" : L"+   Advanced");
    for (int id : {204, 207, 210, 225, 226, 227, 228})
        ShowWindow(opt(id), advanced ? SW_SHOW : SW_HIDE);
    for (int id : {220, IDOK, IDCANCEL}) {
        RECT r;
        GetWindowRect(opt(id), &r);
        POINT p{r.left, r.top};
        ScreenToClient(options, &p);
        SetWindowPos(opt(id), nullptr, p.x, advanced ? 619 : 521, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    }
    RECT r, client;
    GetWindowRect(options, &r);
    GetClientRect(options, &client);
    int height = (advanced ? 667 : 569) + r.bottom - r.top - client.bottom;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(options, MONITOR_DEFAULTTONEAREST), &mi);
    SetWindowPos(options, nullptr, r.left,
                 std::max(mi.rcWork.top, std::min(r.top, mi.rcWork.bottom - height)),
                 r.right - r.left, height, SWP_NOZORDER);
    RedrawWindow(options, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
inline void managerForm() {
    auto w = options;
    heading(L"Manager", 20, 14);
    heading(L"Sidebar statistics", 427, 14);
    const wchar_t *flags[] = {L"Start minimized",
                              L"Show input row when available",
                              L"Case-sensitive search",
                              L"Follow newest output",
                              L"Private committed memory",
                              L"Working set",
                              L"Uptime",
                              L"Input mode",
                              L"Process ID"};
    int i = 0;
    for (bool flag : {minimized, prefs.showInput, prefs.caseSensitive, prefs.follow,
                      prefs.privateBytes, prefs.working, prefs.uptime, prefs.mode, prefs.showPid}) {
        button(w, flags[i], 240 + i, i < 4 ? 20 : 427, 46 + (i < 4 ? i : i - 4) * 35, 361, 30);
        check(240 + i, flag);
        i++;
    }
    heading(L"Display and performance", 20, 234);
    const wchar_t *titles[] = {L"Maximum tab rows (1-2)",         L"Output batching (40-2000 ms)",
                               L"Stats interval (1-120 seconds)", L"Mouse wheel lines (1-20)",
                               L"New history limit (characters)", L"New font size (7-32 pt)"};
    i = 0;
    for (int n : {prefs.rows, prefs.refresh, prefs.sample, prefs.wheel, prefs.history * 1024,
                  prefs.points}) {
        int x = i % 2 ? 427 : 20, y = 269 + (i / 2) * 36;
        label(w, titles[i], x, y, 248);
        fieldValue(250 + i, x + 253, y, 108, to_wstring(n));
        i++;
    }
    heading(L"All profiles", 20, 391);
    label(w, L"Edit profiles.txt with the manager closed, or apply a default below when saving.",
          20, 419, 754);
    button(w, L"Open config folder", 260, 20, 451, 202);
    button(w, L"Apply history to all", 238, 235, 451, 247);
    button(w, L"Apply font to all", 239, 494, 451, 246);
    label(w, L"Bulk changes apply on each script's next launch.", 20, 518, 525);
    footer(521);
}
inline void saveManager() {
    Preferences n;
    n.showInput = checked(241);
    n.caseSensitive = checked(242);
    n.follow = checked(243);
    n.privateBytes = checked(244);
    n.working = checked(245);
    n.uptime = checked(246);
    n.mode = checked(247);
    n.showPid = checked(248);
    n.rows = number(250);
    n.refresh = number(251);
    n.sample = number(252);
    n.wheel = number(253);
    n.history = number(254);
    n.points = number(255);
    if (n.history < 8192 || n.history > 524288)
        return warn(options, L"Use 8192 to 524288 characters.");
    n.history = (n.history + 1023) / 1024;
    if (!n.valid())
        return warn(options, L"Check the ranges beside the settings.");
    auto copy = profiles;
    for (auto &p : copy) {
        if (checked(238))
            p.history = n.history;
        if (checked(239))
            p.points = n.points;
    }
    auto before = prefs;
    prefs = n;
    if (!save(settingsPath(), copy, checked(240))) {
        prefs = before;
        return warn(options, L"Could not save settings.");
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
    p.history = (number(208) + 1023) / 1024;
    p.points = number(209);
    p.grace = number(210);
    p.mode = choice(211);
    p.priority = choice(212);
    p.autostart = checked(230);
    p.restart = checked(231);
    p.dashboard = checked(232);
    p.highlight = checked(233);
    p.input = checked(234);
    p.ansi = checked(235);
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
        if (!p.valid() || number(208) < 8192 || !fs::path(p.path).is_absolute() ||
            (!p.dir.empty() && !fs::path(p.dir).is_absolute()))
            return warn(options, L"Check the name, absolute path, folder, interpreter, history, "
                                 L"font (7–32) and timeout (1–120 s).");
        if (!p.mask(mask))
            return warn(options, L"Choose available CPUs or click Auto.");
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
        return warn(options, L"Unable to save settings.");
    profiles.swap(copy);
    DestroyWindow(options);
    commitProfile(editing, p, remove);
}
inline LRESULT CALLBACK settingsProc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_CREATE:
        options = w;
        if (manager)
            managerForm();
        else
            editorForm();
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
        else if (id == 222) {
            do {
                cpuPage = (cpuPage + 1) % 4;
            } while (!((allowed >> (cpuPage * 16)) & 65535));
            cores();
        } else if (id == 223) {
            for (int k = 0; k < 64; k++)
                check(300 + k, false);
        } else if (id == 224)
            toggleAdvanced();
        else if (id == 260)
            ShellExecuteW(w, L"open", settingsPath().parent_path().c_str(), nullptr, nullptr,
                          SW_SHOW);
        else if ((id >= 230 && id <= 249) || (id >= 300 && id < 364))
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
    advanced = false;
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
