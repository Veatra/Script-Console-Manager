// Script View Manager 1.1.0 | Dark, tabbed Win32 viewer for independent processes.
// Only the UI thread changes slots. Worker messages carry no pointers so stale
// notifications are harmless when a profile is removed or restarted.
#include "view.hpp"
namespace svm {
struct Slot {
    std::unique_ptr<Run> run;
    wstring state = L"Stopped", draft;
    bool live = false, stopping = false, relaunch = false, unread = false;
    int failures = 0;
    ULONGLONG since = 0, retry = 0, deadline = 0;
};
vector<Slot> slots;
bool closing = false, paused = false, renderPending = false;
int perPage = 1, pageFirst = 0;
constexpr int Start = 100, Stop = 101, Restart = 102, Pause = 103, Clear = 104, Settings = 105,
              Add = 106, Find = 107, Send = 108, Prev = 110, Next = 111, Status = 112,
              EditProfile = 113, Earlier = 114, CopyAll = 115, Latest = 116, Tab = 500;
HWND item(int id) { return GetDlgItem(mainWindow, id); }
Slot *selected() { return active >= 0 ? &slots[active] : nullptr; }
bool running(int i) { return slots[i].live || slots[i].retry; }
void setText(HWND w, const wstring &text) {
    if (value(w) != text)
        SetWindowTextW(w, text.c_str());
}
void position(HWND w, int x, int y, int width, int h) {
    MoveWindow(w, x, y, std::max(width, 1), h, TRUE);
}
void layout() {
    RECT r;
    GetClientRect(mainWindow, &r);
    int width = r.right, height = r.bottom, n = int(slots.size());
    bool line = selected() && selected()->live && selected()->run->cfg.input &&
                selected()->run->cfg.mode != Keys && prefs.showInput;
    int available = std::max(100, width - 100 - 106 - 44);
    int cols = std::max(2, available / 97);
    perPage = cols * prefs.rows;
    pageFirst = active < 0 ? 0 : active / perPage * perPage;
    int count = std::min(n - pageFirst, perPage);
    int rows = count > cols ? 2 : 1, top = 9 + rows * 29;
    for (int k = 0; k < 64; k++) {
        HWND b = item(Tab + k);
        if (k >= pageFirst && k < pageFirst + count) {
            int i = k - pageFirst;
            int w = std::min(201, available / std::max(1, std::min(cols, count)));
            position(b, 96 + (i % cols) * w, 4 + (i / cols) * 29, w - 3, 26);
            setText(b, profiles[k].name);
            ShowWindow(b, SW_SHOWNA);
        } else
            ShowWindow(b, SW_HIDE);
    }
    ShowWindow(item(Prev), n > perPage ? SW_SHOWNA : SW_HIDE);
    ShowWindow(item(Next), n > perPage ? SW_SHOWNA : SW_HIDE);
    position(output, 96, top, width - 101, height - top - (line ? 39 : 5));
    position(input, 96, height - 34, width - 174, 28);
    position(item(Send), width - 73, height - 34, 68, 28);
    ShowWindow(input, line ? SW_SHOWNA : SW_HIDE);
    ShowWindow(item(Send), line ? SW_SHOWNA : SW_HIDE);
    position(item(Status), 5, height - 198, 85, 155);
    position(item(Settings), 5, height - 37, 85, 31);
    for (int id = 122; id <= 124; id++)
        position(item(id), width - (125 - id) * 34, 0, 34, 30);
    RedrawWindow(mainWindow, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
void focusTab() {
    auto s = selected();
    SetFocus(s && IsWindowVisible(input) && IsWindowEnabled(input) ? input : output);
}
void status() {
    auto s = selected();
    bool live = s && s->live;
    bool line =
        prefs.showInput && live && s->run->cfg.input && s->run->cfg.mode != Keys && !s->stopping;
    EnableWindow(item(EditProfile), s && !closing);
    EnableWindow(input, line);
    EnableWindow(item(Send), line);
    EnableWindow(item(Start), s && !live && !closing);
    EnableWindow(item(Stop), s && (live || s->retry));
    EnableWindow(item(Restart), live && !s->stopping && !closing);
    EnableWindow(item(Pause), s != nullptr);
    EnableWindow(item(Clear), s != nullptr);
    setText(item(Stop), s && s->stopping ? L"Force stop"
                        : s && s->retry  ? L"Cancel retry"
                                         : L"Stop");
    setText(item(Pause), paused ? L"Resume" : L"Pause");
    wstring lineText = s ? s->state : L"Ready";
    if (live) {
        auto &r = *s->run;
        if (prefs.showPid)
            lineText += L"\nPID " + to_wstring(r.pid);
        if (!IsIconic(mainWindow)) {
            PROCESS_MEMORY_COUNTERS_EX pm{};
            if ((prefs.privateBytes || prefs.working) &&
                GetProcessMemoryInfo(r.process, (PROCESS_MEMORY_COUNTERS *)&pm, sizeof(pm))) {
                auto stat = [](SIZE_T bytes) {
                    wchar_t buf[48];
                    swprintf_s(buf, 48, L"%.1f MiB", double(bytes) / 1048576);
                    return wstring(buf);
                };
                if (prefs.privateBytes)
                    lineText += L"\nPrivate\n" + stat(pm.PrivateUsage);
                if (prefs.working)
                    lineText += L"\nResident\n" + stat(pm.WorkingSetSize);
            }
            if (prefs.uptime) {
                auto sec = (GetTickCount64() - s->since) / 1000;
                wchar_t t[40];
                swprintf_s(t, 40, L"\n%llu:%02llu:%02llu", sec / 3600, sec / 60 % 60, sec % 60);
                lineText += t;
            }
            if (prefs.mode)
                lineText += !r.cfg.input         ? L"\nRead only"
                            : r.cfg.mode == Keys ? L"\nHotkeys"
                                                 : L"\nLine input";
        }
    }
    if (paused)
        lineText += L"\nPaused";
    if (value(item(Status)) != lineText) {
        SetWindowTextW(item(Status), lineText.c_str());
        InvalidateRect(item(Status), nullptr, TRUE);
    }
    if (live && !IsIconic(mainWindow) && (prefs.privateBytes || prefs.working || prefs.uptime))
        SetTimer(mainWindow, 3, prefs.sample * 1000, nullptr);
    else
        KillTimer(mainWindow, 3);
}
void render() {
    if (IsIconic(mainWindow) || paused)
        return;
    auto s = selected();
    if (!s || !s->run) {
        view.message(s ? s->state
                       : L"Add a script to get started.\n\nChoose a script and interpreter, save "
                         L"the profile, then press Play.");
        return;
    }
    auto &run = *s->run;
    std::deque<Line> lines;
    {
        std::lock_guard<std::mutex> guard(run.lock);
        lines = run.screen.lines;
    }
    if (run.cfg.dashboard)
        view.top = 0;
    view.show(std::move(lines), run.cfg.points, run.cfg.highlight,
              !run.cfg.dashboard && prefs.follow);
}
void choose(int i) {
    if (auto old = selected())
        old->draft = value(input);
    view.left = view.top = 0;
    active = i;
    paused = false;
    if (auto s = selected())
        s->unread = false;
    SetWindowTextW(input, active < 0 ? L"" : slots[active].draft.c_str());
    layout();
    status();
    render();
    if (!options)
        focusTab();
}
void commitProfile(int index, const Profile &, bool remove) {
    if (remove) {
        slots.erase(slots.begin() + index);
        active = -1;
        index = std::min(index, int(slots.size()) - 1);
    } else if (index < 0) {
        slots.emplace_back();
        index = int(slots.size()) - 1;
    }
    choose(index);
}
void launch(int i, bool manual = true) {
    auto &s = slots[i];
    if (s.live || closing)
        return;
    s.retry = 0;
    s.deadline = 0;
    s.relaunch = s.stopping = false;
    if (manual)
        s.failures = 0;
    s.run = std::make_unique<Run>();
    auto error = s.run->start(mainWindow, profiles[i]);
    s.live = error.empty();
    s.since = GetTickCount64();
    s.state = s.live ? L"Running" : error;
    if (!s.live) {
        s.run.reset();
        s.unread = true;
    }
    if (i == active) {
        paused = false;
        layout();
        status();
        render();
    }
    InvalidateRect(item(Tab + i), nullptr, FALSE);
}
void stop(int i, bool again) {
    Slot &s = slots[i];
    s.retry = 0;
    if (!s.live) {
        s.state = L"Stopped";
        status();
        return;
    }
    if (s.stopping) {
        auto pid = s.run->pid;
        if (MessageBoxW(mainWindow, L"End this process immediately? Unsaved work may be lost.",
                        L"Force stop", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES &&
            s.live && s.run->pid == pid) {
            s.relaunch = false;
            if (!TerminateProcess(s.run->process, 1))
                warn(mainWindow, L"Windows could not terminate this process.");
        }
        return;
    }
    s.relaunch = again;
    s.stopping = true;
    s.deadline = GetTickCount64() + 1000ULL * s.run->cfg.grace;
    s.state = again ? L"Restart requested" : L"Stopping";
    s.run->requestStop();
    SetTimer(mainWindow, 2, 250, nullptr);
    status();
}
void service() {
    bool timed = false, live = false;
    auto now = GetTickCount64();
    for (int i = 0; i < int(slots.size()); ++i) {
        auto &s = slots[i];
        if (s.live && s.run->done) {
            auto code = s.run->exitCode;
            s.live = false;
            s.deadline = 0;
            s.state = L"Exited\ncode " + to_wstring(code);
            bool again = s.relaunch;
            if (!s.stopping && code && s.run->cfg.restart && !closing) {
                if (now - s.since > 60000)
                    s.failures = 0;
                auto delay = retryDelay(++s.failures);
                if (delay) {
                    s.retry = now + delay * 1000;
                    s.state += L"\nRetry in " + to_wstring(delay) + L" s";
                } else
                    s.state += L"\nRetry limit";
            }
            s.stopping = s.relaunch = false;
            if (again && !closing)
                launch(i);
            if (i == active) {
                layout();
                render();
                if (!options)
                    focusTab();
            }
            InvalidateRect(item(Tab + i), nullptr, FALSE);
        }
        if (s.deadline && now >= s.deadline) {
            s.deadline = 0;
            s.state = L"Still running  /  force stop available";
            if (closing) {
                closing = false;
                EnableWindow(item(Add), TRUE);
                EnableWindow(item(Settings), TRUE);
                choose(i);
            }
        }
        if (s.retry && now >= s.retry && !closing)
            launch(i, false);
        timed |= bool(s.retry || s.deadline);
        live |= s.live;
    }
    if (!timed)
        KillTimer(mainWindow, 2);
    else
        SetTimer(mainWindow, 2, 250, nullptr);
    status();
    if (closing && !live)
        DestroyWindow(mainWindow);
}
void changes() {
    renderPending = false;
    for (int i = 0; i < int(slots.size()); ++i) {
        auto &s = slots[i];
        if (!s.run || !s.run->dirty.exchange(false))
            continue;
        if (i == active && !IsIconic(mainWindow)) {
            if (!paused)
                render();
        } else if (!s.unread) {
            s.unread = true;
            InvalidateRect(item(Tab + i), nullptr, FALSE);
        }
    }
}
void sendLine() {
    auto s = selected();
    if (!s || !s->live || !IsWindowEnabled(input))
        return;
    if (s->run->send(utf8(value(input)) + "\n"))
        SetWindowTextW(input, L"");
    else
        warn(mainWindow, L"Input is full or the process closed its input stream.");
    focusTab();
}
void search(bool prev = false) { view.search(value(findBox), prev); }
void action(int id) {
    if (id >= Tab && id < Tab + int(slots.size())) {
        choose(id - Tab);
        return;
    }
    auto s = selected();
    if (id == 122) {
        ShowWindow(mainWindow, SW_MINIMIZE);
        return;
    }
    if (id == 123) {
        ShowWindow(mainWindow, IsZoomed(mainWindow) ? SW_RESTORE : SW_MAXIMIZE);
        return;
    }
    if (id == 124) {
        PostMessageW(mainWindow, WM_CLOSE, 0, 0);
        return;
    }
    if (id == Add || id == Settings || id == EditProfile) {
        if (!closing)
            showSettings(id == Settings ? -2 : id == Add ? -1 : active);
        return;
    }
    if (id == Find || id == Earlier) {
        search(id == Earlier);
        return;
    }
    if (id == CopyAll) {
        view.copy(true);
        return;
    }
    if (id == Latest) {
        paused = false;
        render();
        view.top = view.extent(false);
        view.update();
        status();
        return;
    }
    if (!s)
        return;
    if (id == Start)
        launch(active);
    if (id == Stop || id == Restart) {
        stop(active, id == Restart);
        return;
    }
    if (id == Pause) {
        paused = !paused;
        status();
        render();
        return;
    }
    if (id == Clear && s->run) {
        {
            std::lock_guard<std::mutex> guard(s->run->lock);
            s->run->screen.clearRows();
        }
        paused = false;
        status();
        render();
    }
    if (id == Send)
        sendLine();
    if (id == Prev || id == Next) {
        int size = int(slots.size());
        int next = pageFirst + perPage;
        choose(id == Next ? (next >= size ? 0 : next) : (pageFirst ? pageFirst - 1 : size - 1));
        return;
    }
    focusTab();
}
LRESULT CALLBACK searchProc(HWND w, UINT m, WPARAM a, LPARAM b, UINT_PTR, DWORD_PTR) {
    auto result = DefSubclassProc(w, m, a, b);
    if ((m == WM_PAINT || m == WM_PRINTCLIENT) && GetWindowTextLengthW(w) == 0 && GetFocus() != w) {
        auto dc = m == WM_PAINT ? GetDC(w) : (HDC)a;
        auto old = SelectObject(dc, smallFont);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(119, 134, 152));
        RECT r;
        GetClientRect(w, &r);
        r.left += 5;
        DrawTextW(dc, L"Search...", -1, &r, DT_SINGLELINE | DT_VCENTER);
        SelectObject(dc, old);
        if (m == WM_PAINT)
            ReleaseDC(w, dc);
    }
    if (m == WM_SETFOCUS || m == WM_KILLFOCUS)
        InvalidateRect(w, nullptr, TRUE);
    return result;
}
void init(HWND w) {
    mainWindow = w;
    auto caption = [&](const wchar_t *t, int y) {
        auto c = control(w, L"STATIC", t, -1, 8, y, 82, 22, SS_CENTERIMAGE);
        SendMessageW(c, WM_SETFONT, (WPARAM)smallFont, FALSE);
    };
    auto tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP,
                               CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, w,
                               nullptr, GetModuleHandleW(nullptr), nullptr);
    auto icon = [&](int id, int x, int y, int width, const wchar_t *title) {
        auto b = button(w, title, id, x, y, width, 28);
        TOOLINFOW ti{};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        ti.hwnd = w;
        ti.uId = (UINT_PTR)b;
        ti.lpszText = const_cast<wchar_t *>(title);
        SendMessageW(tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    };
    caption(L"PROCESS", 5);
    icon(Start, 5, 30, 27, L"Start");
    icon(Stop, 34, 30, 27, L"Stop / cancel retry");
    icon(Restart, 63, 30, 27, L"Restart");
    button(w, L"+ Add", Add, 5, 62, 42, 27);
    button(w, L"Edit", EditProfile, 49, 62, 41, 27);
    caption(L"OUTPUT", 99);
    button(w, L"Pause", Pause, 5, 124, 85, 26);
    button(w, L"Clear", Clear, 5, 154, 85, 26);
    button(w, L"Copy all", CopyAll, 5, 184, 85, 26);
    button(w, L"Latest", Latest, 5, 214, 85, 26);
    findBox = edit(w, 109, 5, 254, 85);
    SendMessageW(findBox, WM_SETFONT, (WPARAM)smallFont, FALSE);
    button(w, L"Previous", Earlier, 5, 282, 85, 26);
    button(w, L"Next", Find, 5, 312, 85, 26);
    button(w, L"<", Prev, 5, 346, 41, 26);
    button(w, L">", Next, 49, 346, 41, 26);
    button(w, L"Settings", Settings, 5, 560, 85);
    button(w, L"\u2014", 122, 0, 0, 34);
    button(w, L"\u25a1", 123, 0, 0, 34);
    button(w, L"\u00d7", 124, 0, 0, 34);
    for (int i = 0; i < 64; i++)
        button(w, L"", Tab + i, 0, 0, 1);
    output = control(w, L"SVM.View", L"", 120, 96, 42, 600, 370, WS_TABSTOP);
    input = edit(w, 121, 96, 478, 500);
    button(w, L"Send", Send, 700, 478, 90);
    control(w, L"STATIC", L"", Status, 5, 390, 85, 155, SS_OWNERDRAW);
    SetWindowSubclass(findBox, searchProc, 1, 0);
    slots.resize(profiles.size());
    choose(profiles.empty() ? -1 : 0);
}
LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_APP + 50:
        layout();
        status();
        render();
        focusTab();
        return 0;
    case WM_NCCALCSIZE:
        return 0;
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(b), GET_Y_LPARAM(b)};
        ScreenToClient(w, &p);
        RECT r;
        GetClientRect(w, &r);
        if (!IsZoomed(w) && !(p.x >= r.right - 102 && p.y < 30)) {
            bool l = p.x < 5, h = p.x >= r.right - 5, t = p.y < 4, d = p.y >= r.bottom - 5;
            if (t)
                return l ? HTTOPLEFT : h ? HTTOPRIGHT : HTTOP;
            if (d)
                return l ? HTBOTTOMLEFT : h ? HTBOTTOMRIGHT : HTBOTTOM;
            if (l)
                return HTLEFT;
            if (h)
                return HTRIGHT;
        }
        if (p.y < 33 && ChildWindowFromPointEx(w, p, CWP_SKIPINVISIBLE) == w)
            return HTCAPTION;
        return HTCLIENT;
    }
    case WM_GETMINMAXINFO: {
        auto info = (MINMAXINFO *)b;
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi);
        info->ptMaxPosition = {mi.rcWork.left - mi.rcMonitor.left,
                               mi.rcWork.top - mi.rcMonitor.top};
        info->ptMaxSize = {mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top};

        ((MINMAXINFO *)b)->ptMinTrackSize = {620, 580};
        return 0;
    }
    case WM_CREATE:
        init(w);
        return 0;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        return SendMessageW(output, m, a, b);
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        return colors(m, a);
    case WM_DRAWITEM: {
        auto &d = *(DRAWITEMSTRUCT *)b;
        if (d.CtlID == Status) {
            auto r = d.rcItem;
            paint(d.hDC, r, field);
            InflateRect(&r, -5, -5);
            SelectObject(d.hDC, smallFont);
            SetBkMode(d.hDC, TRANSPARENT);
            SetTextColor(d.hDC, fg);
            auto text = value(d.hwndItem);
            DrawTextW(d.hDC, text.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
            return TRUE;
        }
        int i = int(d.CtlID) - Tab;
        if (i >= 0 && i < int(slots.size())) {
            auto &s = slots[i];
            drawButton(d, i == active,
                       s.live    ? rgb(profiles[i].color)
                       : s.retry ? RGB(245, 188, 100)
                                 : muted,
                       s.unread);
        } else
            drawButton(d);
        return TRUE;
    }
    case WM_SIZE:
        if (output) {
            static bool restoring = false;
            if (a != SIZE_MINIMIZED) {
                layout();
                if (restoring) {
                    restoring = false;
                    changes();
                    render();
                }
                if (auto s = selected())
                    s->unread = false;
                status();
                view.update();
            } else {
                restoring = true;
                KillTimer(w, 3);
            }
        }
        return 0;
    case WM_COMMAND:
        if (HIWORD(a) == BN_CLICKED)
            action(LOWORD(a));
        return 0;
    case OUTPUT:
        if (!IsIconic(w) && !renderPending) {
            renderPending = true;
            SetTimer(w, 1, prefs.refresh, nullptr);
        }
        return 0;
    case EXITED:
        service();
        return 0;
    case WM_TIMER:
        if (a == 1) {
            KillTimer(w, 1);
            changes();
        } else if (a == 2)
            service();
        else
            status();
        return 0;
    case WM_CLOSE: {
        if (options)
            return 0;
        if (std::any_of(slots.begin(), slots.end(), [](auto &s) { return s.live; })) {
            if (MessageBoxW(w,
                            L"Request shutdown of all running scripts and close? Minimize instead "
                            L"to keep collecting output.",
                            L"Close Script View Manager",
                            MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
                return 0;
        }
        closing = true;
        EnableWindow(item(Add), FALSE);
        EnableWindow(item(Settings), FALSE);
        for (int i = 0; i < int(slots.size()); i++) {
            auto &s = slots[i];
            s.retry = 0;
            s.relaunch = false;
            if (s.live && !s.stopping)
                stop(i, false);
            else if (s.live && !s.deadline) {
                closing = false;
                EnableWindow(item(Add), TRUE);
                EnableWindow(item(Settings), TRUE);
                choose(i);
            }
        }
        service();
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, m, a, b);
}
bool keyboard(MSG &msg) {
    if (options)
        return IsDialogMessageW(options, &msg);
    bool ctrl = GetKeyState(VK_CONTROL) < 0;
    if (msg.message == WM_KEYDOWN) {
        if (ctrl && msg.wParam == VK_TAB && !slots.empty()) {
            int count = int(slots.size());
            choose((active + (GetKeyState(VK_SHIFT) < 0 ? -1 : 1) + count) % count);
            return true;
        }
        if (ctrl && msg.wParam == 'F') {
            SetFocus(findBox);
            SendMessageW(findBox, EM_SETSEL, 0, -1);
            return true;
        }
        if (msg.wParam == VK_RETURN && msg.hwnd == input) {
            sendLine();
            return true;
        }
        if (msg.wParam == VK_RETURN && msg.hwnd == findBox) {
            search(GetKeyState(VK_SHIFT) < 0);
            return true;
        }
        if (msg.wParam == VK_ESCAPE) {
            focusTab();
            return true;
        }
    }
    auto s = selected();
    if (msg.hwnd == output && msg.message == WM_CHAR && !ctrl && s && s->live && !s->stopping &&
        s->run->cfg.input && s->run->cfg.mode == Keys) {
        if (msg.wParam < 128) {
            if (!s->run->send(std::string(1, char(msg.wParam))))
                MessageBeep(MB_OK);
        }
        return true;
    }
    return false;
}
int app(HINSTANCE instance) {
    Handle single;
    single.reset(CreateMutexW(nullptr, FALSE, L"Local\\ScriptViewManager.1"));
    if (!single || GetLastError() == ERROR_ALREADY_EXISTS) {
        warn(nullptr, L"Script View Manager is already running or cannot obtain its session lock.");
        return 1;
    }
    if (!load(settingsPath(), profiles, minimized)) {
        warn(nullptr, L"Cannot read %LOCALAPPDATA%\\ScriptViewManager\\profiles.txt. Back up or "
                      L"repair the file. No scripts started.");
        return 1;
    }
    // Keep an unclean-exit marker, never script output. The session mutex
    // excludes duplicate launches while a healthy manager is still running.
    auto marker = settingsPath().parent_path() / L"session.lock";
    std::error_code ec;
    fs::create_directories(marker.parent_path(), ec);
    Handle session;
    session.reset(CreateFileW(marker.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr));
    DWORD markerError = GetLastError();
    if (session.h == INVALID_HANDLE_VALUE) {
        warn(nullptr, L"Cannot create session marker. Check permissions in Local AppData.");
        return 1;
    }
    bool safeStart = markerError == ERROR_ALREADY_EXISTS;
    INITCOMMONCONTROLSEX initControls{sizeof(initControls), ICC_WIN95_CLASSES};
    InitCommonControlsEx(&initControls);
    back = CreateSolidBrush(bg);
    editor = CreateSolidBrush(field);
    auto makeFont = [](int weight) {
        return CreateFontW(-15, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY,
                           0, L"Segoe UI");
    };
    smallFont = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                            CLEARTYPE_QUALITY, 0, L"Segoe UI");
    font = makeFont(FW_NORMAL);
    heavy = makeFont(FW_SEMIBOLD);
    WNDCLASSW c{};
    c.hInstance = instance;
    c.hbrBackground = back;
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    if (!c.hIcon)
        c.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    c.lpfnWndProc = viewProc;
    c.lpszClassName = L"SVM.View";
    c.hCursor = LoadCursorW(nullptr, IDC_IBEAM);
    RegisterClassW(&c);
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.lpfnWndProc = settingsProc;
    c.lpszClassName = L"SVM.Settings";
    RegisterClassW(&c);
    c.lpfnWndProc = proc;
    c.lpszClassName = L"SVM.Main";
    RegisterClassW(&c);
    HWND w = CreateWindowW(c.lpszClassName, L"Script View Manager",
                           WS_POPUP | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX |
                               WS_CLIPCHILDREN,
                           std::max(0, (GetSystemMetrics(SM_CXSCREEN) - 1060) / 2),
                           std::max(0, (GetSystemMetrics(SM_CYSCREEN) - 670) / 2), 1060, 670,
                           nullptr, nullptr, instance, nullptr);
    if (!w)
        return 1;
    ShowWindow(w, minimized && !safeStart ? SW_SHOWMINNOACTIVE : SW_SHOW);
    if (safeStart)
        warn(w, L"The last session ended unexpectedly. Autostart was skipped. Check for surviving "
                L"scripts before starting replacements.");
    for (int i = 0; i < int(profiles.size()); i++)
        if (!safeStart && profiles[i].autostart)
            launch(i);
    if (!minimized)
        focusTab();
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (keyboard(msg))
            continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    slots.clear();
    session.reset();
    DeleteFileW(marker.c_str());
    return 0;
}
} // namespace svm
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) { return svm::app(instance); }
