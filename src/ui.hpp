// Native owner-drawn controls shared by the main window and settings.
#pragma once
#include "process.hpp"
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
namespace svm {
constexpr COLORREF bg = RGB(23, 28, 36), panel = RGB(34, 41, 52), field = RGB(16, 20, 25),
                   fg = RGB(219, 228, 240), muted = RGB(158, 174, 197), accent = RGB(99, 221, 185),
                   danger = RGB(255, 136, 146);
inline HBRUSH back, editor;
inline HFONT font, heavy;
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
    bool toggle = d.CtlID >= 230 && d.CtlID <= 235;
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
    SetTextColor(dc, disabled         ? RGB(102, 116, 132)
                     : primary        ? field
                     : on             ? accent
                     : d.CtlID == 101 ? danger
                                      : fg);
    if (chosen || unread)
        paint(dc, {0, r.bottom - 3, r.right, r.bottom}, chosen ? accent : RGB(125, 170, 255));
    if (dot) {
        paint(dc, {9, 13, 16, 20}, dot);
        r.left += 22;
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
inline void fill(int index) {
    editing = index;
    Profile p = index < 0 ? Profile{} : profiles[index];
    int id = 201;
    for (auto &s : {p.name, p.path, p.args, p.dir, p.python, p.affinity, p.stop,
                    to_wstring(p.history), to_wstring(p.points), to_wstring(p.grace)})
        SetWindowTextW(opt(id++), s.c_str());
    setChoice(211, p.mode);
    setChoice(212, p.priority);
    check(230, p.autostart);
    check(231, p.restart);
    check(232, p.dashboard);
    check(233, p.highlight);
    check(234, p.input);
    check(235, minimized);
    EnableWindow(opt(220), index >= 0 && !running(index));
}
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
inline void buildSettings(HWND w) {
    options = w;
    label(w, L"SCRIPTS  /  AUTOSTART", 18, 12, 240);
    auto list = combo(w, 200, 18, 40, 215, {L"+  New script"});
    for (auto &p : profiles) {
        auto s = (p.autostart ? L"*  " : L"") + p.name;
        SendMessageW(list, CB_ADDSTRING, 0, (LPARAM)s.c_str());
    }
    setChoice(200, editing + 1);
    label(w, L"Tab name", 250, 12, 160);
    edit(w, 201, 250, 40, 205);
    label(w, L"Input and launch mode", 474, 12, 225);
    combo(w, 211, 474, 40, 228,
          {L"Python  /  Line input", L"Python  /  Hotkeys", L"Python  /  Direct",
           L"Program  /  UTF-8"});
    auto row = [&](int id, int y, const wchar_t *name, bool pick) {
        label(w, name, 18, y, 157);
        edit(w, id, 178, y, pick ? 428 : 524);
        if (pick)
            button(w, L"Browse", id == 202 ? 217 : 221, 616, y, 86, 25);
    };
    row(202, 82, L"Script or executable", true);
    row(203, 116, L"Launch arguments", false);
    row(204, 150, L"Working directory", false);
    row(205, 184, L"Python interpreter", true);
    label(w, L"CPU priority", 18, 221, 148);
    combo(w, 212, 18, 246, 152, {L"Idle", L"Below normal", L"Normal", L"Above normal", L"High"});
    label(w, L"Affinity (hex)", 188, 221, 145);
    edit(w, 206, 188, 246, 124);
    label(w, L"History (Ki chars)", 333, 221, 145);
    edit(w, 208, 333, 246, 135);
    label(w, L"Font (pt)", 488, 221, 94);
    edit(w, 209, 488, 246, 78);
    label(w, L"Stop wait (s)", 584, 221, 118);
    edit(w, 210, 584, 246, 118);
    row(207, 286, L"Stop command", false);
    label(w,
          L"Blank uses Ctrl+C in adapted Python or EOF in direct mode. Default folder is the "
          L"script folder.",
          18, 319, 688);
    const wchar_t *toggles[] = {L"Start with manager", L"Restart on failure",
                                L"Dashboard clears",   L"Highlight errors",
                                L"Enable input",       L"App starts minimized"};
    for (int i = 0; i < 6; i++)
        button(w, toggles[i], 230 + i, 18 + 231 * (i % 3), 357 + 40 * (i / 3), 222);
    label(w,
          L"Use Hotkeys for msvcrt.getch().   * = autostart.   Leave affinity empty for all "
          L"available CPUs.",
          18, 441, 688);
    label(w, L"Profile changes take effect on next launch. Save before switching profiles.", 18,
          464, 688);
    button(w, L"Remove", 220, 18, 503, 103);
    button(w, L"Cancel", IDCANCEL, 474, 503, 105);
    button(w, L"Save", IDOK, 591, 503, 111);
    fill(editing);
}
inline void saveOption(bool remove) {
    Profile p;
    int id = 201;
    for (auto dest : {&p.name, &p.path, &p.args, &p.dir, &p.python, &p.affinity, &p.stop})
        *dest = value(opt(id++));
    auto number = [](int k) {
        auto s = value(opt(k));
        return s.size() > 4 || s.find_first_not_of(L"0123456789") != wstring::npos
                   ? 0
                   : _wtoi(s.c_str());
    };
    p.history = number(208);
    p.points = number(209);
    p.grace = number(210);
    p.mode = choice(211);
    p.priority = choice(212);
    p.autostart = checked(230);
    p.restart = checked(231);
    p.dashboard = checked(232);
    p.highlight = checked(233);
    p.input = checked(234);
    DWORD_PTR mask;
    if (remove) {
        if (editing < 0 || running(editing) ||
            MessageBoxW(options, L"Remove this profile? The script file stays on disk.",
                        L"Remove profile", MB_YESNO | MB_DEFBUTTON2) != IDYES)
            return;
    } else {
        if (!p.valid() || !fs::path(p.path).is_absolute() ||
            (!p.dir.empty() && !fs::path(p.dir).is_absolute()))
            return warn(options, L"Enter a name and absolute file path. Check the interpreter, "
                                 L"folder, history (8-512), font (7-32) and timeout (1-120).");
        if (!p.mask(mask))
            return warn(options, L"Use a nonzero hexadecimal mask of available CPUs, e.g. 3 for "
                                 L"CPU 0 and 1, or leave empty.");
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
    if (!save(settingsPath(), copy, checked(235)))
        return warn(options, L"Unable to save settings. Check the Local AppData folder.");
    minimized = checked(235);
    profiles.swap(copy);
    commitProfile(editing, p, remove);
    DestroyWindow(options);
}
inline LRESULT CALLBACK settingsProc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_CREATE:
        buildSettings(w);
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
        if (id == 200 && HIWORD(a) == CBN_SELCHANGE)
            fill(choice(200) - 1);
        else if (id == 217)
            browse(false);
        else if (id == 221)
            browse(true);
        else if (id >= 230 && id <= 235)
            check(id, !checked(id));
        else if (id == IDCANCEL)
            DestroyWindow(w);
        else if (id == IDOK || id == 220)
            saveOption(id == 220);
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
    RECT r{0, 0, 720, 552};
    DWORD style = WS_CAPTION | WS_SYSMENU | WS_POPUP | WS_VISIBLE;
    AdjustWindowRect(&r, style, FALSE);
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    EnableWindow(mainWindow, FALSE);
    if (!CreateWindowW(L"SVM.Settings", L"Settings   /   Script View Manager", style,
                       (area.right + area.left - 720) / 2,
                       std::max(0L, (area.bottom + area.top - 590) / 2), r.right - r.left,
                       r.bottom - r.top, mainWindow, nullptr, GetModuleHandleW(nullptr), nullptr))
        EnableWindow(mainWindow, TRUE);
}
} // namespace svm
