// Script Console Manager 1.2.1 | Dark, tabbed Win32 viewer for independent processes.
// Only the UI thread changes slots. Worker messages carry no pointers so stale
// notifications are harmless when a profile is removed or restarted.
#include "view.hpp"
#include "statistics.hpp"
#include <dwmapi.h>
namespace svm {
struct Slot {
    std::unique_ptr<Run> run;
    wstring state = L"Stopped", draft;
    bool live = false, stopping = false, relaunch = false, unread = false;
    Sample sample;
    unsigned restarts = 0;
    wstring counters;
    ULONGLONG sampleDue = 0;
    bool exited = false;
    DWORD lastCode = 0;
    int failures = 0;
    ULONGLONG planned = 0, since = 0, retry = 0, deadline = 0;
};
vector<Slot> slots;
bool closing = false, paused = false, renderPending = false;
bool visible() { return IsWindowVisible(mainWindow) && !IsIconic(mainWindow); }
int savedTab = 0;
bool quitting = false;
void tray(bool show);
void startup();
void context(int i, POINT pt);
void overview();
LRESULT CALLBACK tabProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
int perPage = 1, pageFirst = 0;
constexpr int Start = 100, Stop = 101, Restart = 102, Pause = 103, Clear = 104, Settings = 105,
              Add = 106, Find = 107, Send = 108, Prev = 110, Next = 111, Status = 112,
              EditProfile = 113, Earlier = 114, CopyAll = 115, Latest = 116, Tab = 500;
HWND item(int id) { return GetDlgItem(mainWindow, id); }
Slot *selected() { return active >= 0 ? &slots[active] : nullptr; }
bool running(int i) { return slots[i].live || slots[i].retry || slots[i].planned; }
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
    bool line =
        selected() && selected()->live && selected()->run->cfg.mode == Lines && prefs.showInput;
    int available = std::max(100, width - 146 - 106 - 12);
    int cols = std::max(2, available / 90);
    perPage = cols * prefs.rows;
    pageFirst = active < 0 ? 0 : active / perPage * perPage;
    int count = std::min(n - pageFirst, perPage);
    int rows = count > cols ? 2 : 1, top = 9 + rows * 29;
    for (int k = 0; k < 64; k++) {
        HWND b = item(Tab + k);
        if (k >= pageFirst && k < pageFirst + count) {
            int i = k - pageFirst;
            int w = std::min(201, available / std::max(1, std::min(cols, count)));
            position(b, 142 + (i % cols) * w, 4 + (i / cols) * 29, w - 3, 26);
            setText(b, profiles[k].name);
            ShowWindow(b, SW_SHOWNA);
        } else
            ShowWindow(b, SW_HIDE);
    }
    ShowWindow(item(Prev), n > perPage ? SW_SHOWNA : SW_HIDE);
    ShowWindow(item(Next), n > perPage ? SW_SHOWNA : SW_HIDE);
    position(output, 142, top, width - 147, height - top - (line ? 39 : 5));
    position(input, 142, height - 34, width - 220, 28);
    position(item(Send), width - 73, height - 34, 68, 28);
    ShowWindow(input, line ? SW_SHOWNA : SW_HIDE);
    ShowWindow(item(Send), line ? SW_SHOWNA : SW_HIDE);
    int sy = n > perPage ? 322 : 293;
    position(item(Status), 5, sy, 131, height - sy - 42);
    position(item(Settings), 5, height - 37, 131, 31);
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
    bool line = prefs.showInput && live && s->run->cfg.mode == Lines && !s->stopping;
    EnableWindow(item(EditProfile), s && !closing);
    EnableWindow(input, line);
    EnableWindow(item(Send), line);
    EnableWindow(item(Start), s && !live && !closing);
    EnableWindow(item(Stop), s && (live || s->retry || s->planned));
    EnableWindow(item(Restart), live && !s->stopping && !closing);
    EnableWindow(item(Pause), s != nullptr);
    EnableWindow(item(Clear), s != nullptr);
    setText(item(Stop), s && s->stopping ? L"Force stop"
                        : s && s->retry  ? L"Cancel retry"
                                         : L"Stop");
    setText(item(Pause), paused ? L"Resume" : L"Pause");
    wstring lineText = s ? s->state : L"Ready";
    if (live && visible()) {
        auto now = GetTickCount64();
        // Resizing and changing pause state also update the sidebar. Keep these
        // notifications independent of expensive or infrequent measurements.
        if (!s->sampleDue || now >= s->sampleDue) {
            s->counters = s->sample.read(*s->run, s->since);
            s->sampleDue = now + 1000ULL * prefs.sample;
            SetTimer(mainWindow, 3, UINT(1000ULL * prefs.sample), nullptr);
        }
        lineText += s->counters;
    } else
        KillTimer(mainWindow, 3);
    if (s && prefs.restarts)
        lineText += L"\nRestarts " + to_wstring(s->restarts);
    if (s && s->exited && prefs.exitCode)
        lineText += L"\nExit " + to_wstring(s->lastCode);
    if (paused)
        lineText += L"\nPaused";
    if (value(item(Status)) != lineText) {
        SetWindowTextW(item(Status), lineText.c_str());
        InvalidateRect(item(Status), nullptr, TRUE);
    }
}
void render() {
    if (!visible() || paused)
        return;
    auto s = selected();
    if (!s || !s->run) {
        view.message(s ? s->state
                       : L"Add a script to get started.\n\nChoose a script and interpreter, save "
                         L"the profile, then press Play.");
        return;
    }
    auto &run = *s->run;
    if (run.cfg.display == Discard) {
        view.message(L"Output discarded by profile settings.");
        return;
    }
    vector<Line> lines;
    uint64_t first;
    {
        std::lock_guard<std::mutex> guard(run.lock);
        lines = run.screen.snapshot();
        first = run.screen.first;
    }
    bool follow =
        prefs.follow == Always || (prefs.follow == Smart && view.top == view.extent(false));
    if (run.screen.dashboard && first != view.first)
        view.top = 0;
    view.show(std::move(lines), run.cfg.points, run.cfg.highlight, !run.screen.dashboard && follow,
              first);
}
void choose(int i) {
    if (auto old = selected())
        old->draft = value(input);
    view.left = view.top = 0;
    view.first = 0;
    view.lines.clear();
    view.offsets.clear();
    view.total = 0;
    active = i;
    paused = false;
    if (auto s = selected()) {
        s->sampleDue = 0;
        s->unread = false;
        if (s->run)
            s->run->dirty = false;
    }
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
    s.planned = 0;
    s.retry = 0;
    s.deadline = 0;
    s.relaunch = s.stopping = false;
    if (manual)
        s.failures = 0;
    bool repeat = bool(s.run);
    s.sample = {};
    s.sampleDue = 0;
    if (i == active) {
        view.lines.clear();
        view.top = 0;
        view.first = 0;
        view.offsets.clear();
        view.total = 0;
    }
    s.run = std::make_unique<Run>();
    wstring error;
    try {
        error = s.run->start(mainWindow, profiles[i]);
    } catch (const std::exception &) {
        error = L"Could not prepare launch. Check paths and environment.";
    }
    s.live = error.empty();
    if (s.live && repeat)
        ++s.restarts;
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
    s.planned = 0;
    s.retry = 0;
    if (!s.live) {
        s.state = L"Stopped";
        if (i == active && !s.run)
            render();
        InvalidateRect(item(Tab + i), nullptr, FALSE);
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
    ULONGLONG nextWake = 0;
    bool live = false;
    auto now = GetTickCount64();
    for (int i = 0; i < int(slots.size()); ++i) {
        auto &s = slots[i];
        if (s.live && s.run->done) {
            auto code = s.run->exitCode;
            s.live = false;
            s.deadline = 0;
            s.lastCode = code;
            s.exited = true;
            s.state = L"Exited";
            bool again = s.relaunch;
            if (!s.stopping && code && s.run->cfg.restart && !closing) {
                if (now - s.since > 60000)
                    s.failures = 0;
                auto delay = retryDelay(++s.failures, s.run->cfg.delay, s.run->cfg.attempts);
                if (delay) {
                    s.retry = now + delay * 1000ULL;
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
            s.state = L"Stop timed out";
            if (closing) {
                closing = false;
                EnableWindow(item(Add), TRUE);
                EnableWindow(item(Settings), TRUE);
                choose(i);
            }
        }
        if (s.retry && now >= s.retry && !closing)
            launch(i, false);
        for (auto due : {s.retry, s.deadline})
            if (due && (!nextWake || due < nextWake))
                nextWake = due;
        live |= s.live;
    }
    if (!nextWake)
        KillTimer(mainWindow, 2);
    else
        SetTimer(mainWindow, 2, UINT(nextWake > now ? nextWake - now : 1), nullptr);
    status();
    if (closing && !live)
        DestroyWindow(mainWindow);
}
void changes() {
    renderPending = false;
    for (int i = 0; i < int(slots.size()); ++i) {
        auto &s = slots[i];
        // Once an inactive tab has an unread mark, leave dirty latched
        // until selection. This avoids wakeups on every subsequent batch.
        if (i != active && (!prefs.indicators || s.unread))
            continue;
        if (!s.run || !s.run->dirty.exchange(false))
            continue;
        if (i == active && visible()) {
            if (!paused)
                render();
        } else if (prefs.indicators && !s.unread) {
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
    if (id == 117) {
        overview();
        return;
    }
    if (id == 118 && s) {
        auto &p = profiles[active];
        auto dir = p.command() ? (p.dir.empty() ? folder() : p.dir)
                               : fs::path(p.path).parent_path().wstring();
        ShellExecuteW(mainWindow, L"open", dir.c_str(), nullptr, nullptr, SW_SHOW);
        return;
    }
    if (id == 119) {
        quitting = true;
        PostMessageW(mainWindow, WM_CLOSE, 0, 0);
        return;
    }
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
    caption(L"PROCESS", 3);
    icon(Start, 5, 27, 42, L"Start script");
    icon(Stop, 50, 27, 41, L"Stop / cancel retry");
    icon(Restart, 94, 27, 42, L"Restart gracefully");
    button(w, L"+ Add", Add, 5, 59, 64, 26);
    button(w, L"Edit", EditProfile, 72, 59, 64, 26);
    button(w, L"Processes", 117, 5, 89, 82, 26);
    button(w, L"Dir", 118, 90, 89, 46, 26);
    caption(L"OUTPUT", 120);
    button(w, L"Pause", Pause, 5, 144, 64, 26);
    button(w, L"Clear", Clear, 72, 144, 64, 26);
    button(w, L"Copy all", CopyAll, 5, 174, 64, 26);
    button(w, L"Latest", Latest, 72, 174, 64, 26);
    findBox = edit(w, 109, 5, 213, 131);
    SendMessageW(findBox, WM_SETFONT, (WPARAM)smallFont, FALSE);
    button(w, L"Previous", Earlier, 5, 243, 64, 26);
    button(w, L"Next", Find, 72, 243, 64, 26);
    button(w, L"<", Prev, 5, 282, 64, 26);
    button(w, L">", Next, 72, 282, 64, 26);
    button(w, L"Settings", Settings, 5, 560, 131);
    button(w, L"\u2014", 122, 0, 0, 34);
    button(w, L"\u25a1", 123, 0, 0, 34);
    button(w, L"\u00d7", 124, 0, 0, 34);
    for (int i = 0; i < 64; i++)
        SetWindowSubclass(button(w, L"", Tab + i, 0, 0, 1), tabProc, 1, 0);
    output = control(w, L"SVM.View", L"", 120, 96, 42, 600, 370, WS_TABSTOP);
    input = edit(w, 121, 96, 478, 500);
    button(w, L"Send", Send, 700, 478, 90);
    control(w, L"STATIC", L"", Status, 5, 390, 131, 155, SS_OWNERDRAW | SS_NOTIFY);
    SetWindowSubclass(findBox, searchProc, 1, 0);
    SendMessageW(tip, TTM_SETMAXTIPWIDTH, 0, 390);
    auto help = [&](int id, const wchar_t *title) {
        TOOLINFOW ti{};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        ti.hwnd = w;
        ti.uId = (UINT_PTR)item(id);
        ti.lpszText = const_cast<wchar_t *>(title);
        SendMessageW(tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    };
    help(117, L"Show all managed processes");
    help(118, L"Open script folder");
    help(103, L"Freeze or resume the view. Capture continues.");
    help(104, L"Clear the selected script's history");
    help(115, L"Copy the current snapshot");
    help(116, L"Resume and jump to the newest output");
    help(114, L"Previous match (Shift+Enter)");
    help(107, L"Next match (Enter)");
    help(110, L"Previous tab page");
    help(111, L"Next tab page");
    help(106, L"Add a new script profile");
    help(113, L"Edit selected profile");
    help(122, L"Minimize");
    help(123, L"Maximize or restore");
    help(124, L"Close according to Settings");
    help(Status,
         L"Private = private committed memory\nPriv.WS = private resident pages\nRAM = working set "
         L"including shared pages\nPeakP / PeakWS = peak private commit / working set\nCPU = share "
         L"of system capacity between samples\nCPU time = cumulative processor time\nUptime = "
         L"elapsed clock time\nMask = CPU affinity in hex\nI/O = cumulative transferred bytes");
    slots.resize(profiles.size());
    choose(profiles.empty() ? -1 : std::clamp(savedTab, 0, int(profiles.size()) - 1));
}
bool trayActive = false;
constexpr UINT TrayEvent = WM_APP + 61;
UINT shellRestart = RegisterWindowMessageW(L"TaskbarCreated");
void tray(bool show) {
    if (show == trayActive)
        return;
    NOTIFYICONDATAW ni{};
    ni.cbSize = sizeof(ni);
    ni.hWnd = mainWindow;
    ni.uID = 1;
    ni.uFlags = NIF_MESSAGE | NIF_TIP | NIF_ICON;
    ni.uCallbackMessage = TrayEvent;
    ni.hIcon = (HICON)SendMessageW(mainWindow, WM_GETICON, ICON_SMALL, 0);
    if (!ni.hIcon)
        ni.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
    wcscpy_s(ni.szTip, L"Script Console Manager");
    if (show) {
        trayActive = Shell_NotifyIconW(NIM_ADD, &ni) != FALSE;
        if (trayActive)
            ShowWindow(mainWindow, SW_HIDE);
        else if (!IsWindowVisible(mainWindow))
            ShowWindow(mainWindow, SW_SHOW);
    } else {
        Shell_NotifyIconW(NIM_DELETE, &ni);
        trayActive = false;
    }
}
void restore() {
    tray(false);
    ShowWindow(mainWindow, SW_RESTORE);
    SetForegroundWindow(mainWindow);
    changes();
    render();
    status();
    focusTab();
}
void overview() {
    wstring report;
    size_t sum = 0;
    for (int i = 0; i < int(slots.size()); ++i) {
        auto &s = slots[i];
        report += profiles[i].name + L"    ";
        if (s.live) {
            PROCESS_MEMORY_COUNTERS_EX pm{};
            report += L"PID " + to_wstring(s.run->pid);
            if (GetProcessMemoryInfo(s.run->process, (PROCESS_MEMORY_COUNTERS *)&pm, sizeof(pm))) {
                sum += pm.PrivateUsage;
                report += L"    " + memory(pm.PrivateUsage) + L" MiB private";
            }
        } else
            report += s.state;
        report += L"\n";
    }
    TASKDIALOGCONFIG dlg{};
    dlg.cbSize = sizeof(dlg);
    dlg.hwndParent = mainWindow;
    auto title = L"Total private memory   " + memory(sum) + L" MiB";
    dlg.pszWindowTitle = L"Managed processes";
    dlg.pszMainInstruction = title.c_str();
    dlg.pszContent = report.c_str();
    dlg.dwCommonButtons = TDCBF_CLOSE_BUTTON;
    if (FAILED(TaskDialogIndirect(&dlg, nullptr, nullptr, nullptr)))
        MessageBoxW(mainWindow, report.c_str(), title.c_str(), MB_OK);
}
void context(int i, POINT pt) {
    if (options || closing)
        return;
    if (i >= 0 && active != i)
        choose(i);
    HMENU menu = CreatePopupMenu();
    if (i >= 0) {
        AppendMenuW(menu, MF_STRING, EditProfile, L"Edit profile…");
        AppendMenuW(menu, MF_STRING, 118, L"Open script folder");
        AppendMenuW(menu, MF_STRING, slots[i].live ? Restart : Start,
                    slots[i].live ? L"Restart" : L"Start");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }
    AppendMenuW(menu, MF_STRING, Add, L"Add profile…");
    AppendMenuW(menu, MF_STRING, 117, L"All processes");
    AppendMenuW(menu, MF_STRING, Settings, L"Settings…");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 119, L"Quit manager");
    int id =
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, mainWindow, nullptr);
    DestroyMenu(menu);
    if (id)
        action(id);
}
void moveTab(int from, int to) {
    if (from == to || from < 0 || to < 0 || from >= int(profiles.size()) ||
        to >= int(profiles.size()))
        return;
    auto reorder = [&](auto &v) {
        if (from < to)
            std::rotate(v.begin() + from, v.begin() + from + 1, v.begin() + to + 1);
        else
            std::rotate(v.begin() + to, v.begin() + from, v.begin() + from + 1);
    };
    auto copy = profiles;
    reorder(copy);
    if (!save(settingsPath(), copy, minimized))
        return warn(mainWindow, configError);
    if (selected())
        selected()->draft = value(input);
    profiles.swap(copy);
    reorder(slots);
    active = -1;
    choose(to);
}
LRESULT CALLBACK tabProc(HWND w, UINT m, WPARAM a, LPARAM b, UINT_PTR, DWORD_PTR) {
    int i = GetDlgCtrlID(w) - Tab;
    if (m == WM_CONTEXTMENU) {
        POINT p;
        GetCursorPos(&p);
        context(i, p);
        return 0;
    }
    if (m == WM_LBUTTONUP && GetCapture() == w) {
        POINT pt{GET_X_LPARAM(b), GET_Y_LPARAM(b)};
        MapWindowPoints(w, mainWindow, &pt, 1);
        HWND hit = ChildWindowFromPointEx(mainWindow, pt, CWP_SKIPINVISIBLE);
        int target = hit ? GetDlgCtrlID(hit) - Tab : -1;
        if (target >= 0 && target < int(slots.size()) && target != i) {
            SendMessageW(w, WM_CANCELMODE, 0, 0);
            moveTab(i, target);
            return 0;
        }
    }
    return DefSubclassProc(w, m, a, b);
}
// Deadlines travel with their slot during reorders. One timer wakes for the
// next start. Manual launch or stop cancels that slot's queued start.
void startup() {
    KillTimer(mainWindow, 4);
    if (closing)
        return;
    auto now = GetTickCount64();
    ULONGLONG next = 0;
    for (int i = 0; i < int(slots.size()); i++)
        if (slots[i].planned) {
            auto due = slots[i].planned;
            if (due <= now)
                launch(i);
            else if (!next || due < next)
                next = due;
        }
    if (next)
        SetTimer(mainWindow, 4, UINT(std::min<ULONGLONG>(next - now, 900000000)), nullptr);
}
void schedule() {
    vector<int> order;
    for (int i = 0; i < int(profiles.size()); i++)
        if (profiles[i].autostart)
            order.push_back(i);
    std::stable_sort(order.begin(), order.end(),
                     [](int a, int b) { return profiles[a].order < profiles[b].order; });
    auto due = GetTickCount64();
    for (int i : order) {
        if (!prefs.stagger)
            launch(i);
        else {
            slots[i].planned = due;
            slots[i].state = L"Queued";
            due += prefs.stagger;
        }
    }
    startup();
    status();
}
// Persist UI-only state separately. Never rewrite a hand-edited TOML file on exit.
auto placementFile() { return fs::path(folder()) / L"window.ini"; }
void storePlacement(HWND w) {
    WINDOWPLACEMENT wp{};
    wp.length = sizeof(wp);
    if (GetWindowPlacement(w, &wp)) {
        auto r = wp.rcNormalPosition;
        std::ofstream out(placementFile());
        out << r.left << " " << r.top << " " << r.right << " " << r.bottom << " " << active << " "
            << (wp.showCmd == SW_SHOWMAXIMIZED);
    }
}
LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == shellRestart && trayActive) {
        trayActive = false;
        tray(true);
        return 0;
    }
    switch (m) {
    case TrayEvent:
        if (b == WM_LBUTTONUP)
            restore();
        if (b == WM_RBUTTONUP) {
            POINT p;
            GetCursorPos(&p);
            auto menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, 1, L"Restore");
            AppendMenuW(menu, MF_STRING, 2, L"Quit");
            SetForegroundWindow(w);
            int id = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, w, nullptr);
            DestroyMenu(menu);
            if (id)
                restore();
            if (id == 2)
                action(119);
        }
        return 0;
    case WM_CONTEXTMENU: {
        POINT p;
        GetCursorPos(&p);
        context(-1, p);
        return 0;
    }
    case WM_APP + 50:
        view.points = 0;
        for (auto &s : slots)
            s.sampleDue = 0;
        KillTimer(w, 1);
        renderPending = false;
        for (auto &s : slots)
            if (!prefs.indicators)
                s.unread = false;
        changes();
        layout();
        status();
        render();
        focusTab();
        return 0;
    case WM_NCACTIVATE:
        // Keep the frame resize contract but suppress default inactive-frame painting.
        return DefWindowProcW(w, m, a, -1);
    case WM_NCPAINT:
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
    case WM_CREATE: {
        DWMNCRENDERINGPOLICY policy = DWMNCRP_DISABLED;
        DwmSetWindowAttribute(w, DWMWA_NCRENDERING_POLICY, &policy, sizeof(policy));
        init(w);
    }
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
            std::wistringstream lines(text);
            wstring line;
            int count = 1 + int(std::count(text.begin(), text.end(), L'\n'));
            int step = std::min(19, int((r.bottom - r.top) / count));
            if (step < 15)
                SelectObject(d.hDC, compactFont);
            r.top = r.bottom - count * step;
            int i = 0;
            while (std::getline(lines, line)) {
                RECT row{r.left, r.top, r.right, r.top + step};
                if (!i || line == L"MEMORY · MiB" || line.rfind(L"CPU ", 0) == 0)
                    paint(d.hDC, {r.left, row.top, r.right, row.top + 1}, panel);
                auto split = line.find(' ');
                if (line.find(L"CPU time ") == 0)
                    split = 8;
                if (!i || line == L"MEMORY · MiB" || line.find(L"Retry") == 0)
                    split = wstring::npos;
                auto label = line.substr(0, split),
                     number = split == wstring::npos ? L"" : line.substr(split + 1);
                SetTextColor(d.hDC, !i ? accent : muted);
                int flags = DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS;
                auto left = row;
                if (!number.empty()) {
                    SIZE size{};
                    GetTextExtentPoint32W(d.hDC, number.c_str(), int(number.size()), &size);
                    left.right = std::max(row.left + 35, row.right - size.cx - 3);
                    row.left = left.right + 2;
                }
                DrawTextW(d.hDC, label.c_str(), -1, &left, flags);
                SetTextColor(d.hDC, fg);
                DrawTextW(d.hDC, number.c_str(), -1, &row, flags | DT_RIGHT);
                r.top += step;
                i++;
            }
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
                tray(false);
                layout();
                if (restoring) {
                    restoring = false;
                    if (auto s = selected())
                        s->sampleDue = 0;
                    changes();
                    render();
                }
                if (auto s = selected())
                    s->unread = false;
                status();
                view.update();
            } else {
                restoring = true;
                KillTimer(w, 1);
                renderPending = false;
                if (prefs.tray)
                    tray(true);
                KillTimer(w, 3);
            }
        }
        return 0;
    case WM_COMMAND:
        if (HIWORD(a) == BN_CLICKED)
            action(LOWORD(a));
        return 0;
    case OUTPUT:
        if (visible() && !renderPending) {
            renderPending = true;
            SetTimer(w, 1, prefs.refresh, nullptr);
        }
        return 0;
    case EXITED:
        service();
        return 0;
    case WM_TIMER:
        if (a == 4) {
            startup();
            return 0;
        }
        if (a == 1) {
            KillTimer(w, 1);
            changes();
        } else if (a == 2)
            service();
        else if (a == 3) {
            if (auto s = selected())
                s->sampleDue = 0;
            status();
        }
        return 0;
    case WM_CLOSE: {
        if (options)
            return 0;
        bool quit = quitting;
        quitting = false;
        if (!quit && prefs.close == 1) {
            ShowWindow(w, SW_MINIMIZE);
            return 0;
        }
        if (prefs.close != 2 &&
            std::any_of(slots.begin(), slots.end(), [](auto &s) { return s.live; })) {
            if (MessageBoxW(w,
                            L"Request shutdown of all running scripts and close? Minimize instead "
                            L"to keep collecting output.",
                            L"Close Script Console Manager",
                            MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
                return 0;
        }
        closing = true;
        KillTimer(w, 4);
        EnableWindow(item(Add), FALSE);
        EnableWindow(item(Settings), FALSE);
        for (int i = 0; i < int(slots.size()); i++) {
            auto &s = slots[i];
            s.planned = 0;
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
        storePlacement(w);
        tray(false);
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
        if (ctrl && msg.wParam == 'Q') {
            action(119);
            return true;
        }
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
        s->run->cfg.mode == Keys) {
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
    // Keep the original mutex identity to prevent old and renamed builds running together.
    single.reset(CreateMutexW(nullptr, FALSE, L"Local\\ScriptViewManager.1"));
    if (!single || GetLastError() == ERROR_ALREADY_EXISTS) {
        warn(nullptr, L"Script Console Manager is already running or cannot obtain its session lock.");
        return 1;
    }
    if (!load(settingsPath(), profiles, minimized)) {
        warn(nullptr, L"Cannot load config.toml. No scripts started.\\n" + configError);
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
        warn(nullptr,
             L"Cannot create session marker. Check permissions in the application folder.");
        return 1;
    }
    bool safeStart = markerError == ERROR_ALREADY_EXISTS;
    INITCOMMONCONTROLSEX initControls{sizeof(initControls), ICC_WIN95_CLASSES};
    InitCommonControlsEx(&initControls);
    fonts();
    back = CreateSolidBrush(bg);
    editor = CreateSolidBrush(field);
    auto makeFont = [](int weight) {
        return CreateFontW(-15, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY,
                           0, L"Segoe UI");
    };
    smallFont = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                            CLEARTYPE_QUALITY, 0, L"Segoe UI");
    compactFont = CreateFontW(-11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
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
    RECT pos{};
    bool zoom = false;
    std::ifstream saved(placementFile());
    bool remembered =
        (saved >> pos.left >> pos.top >> pos.right >> pos.bottom >> savedTab >> zoom) &&
        pos.left >= -100000 && pos.top >= -100000 && pos.right <= 100000 && pos.bottom <= 100000 &&
        (long long)pos.right - pos.left >= 620 && (long long)pos.bottom - pos.top >= 580 &&
        MonitorFromRect(&pos, MONITOR_DEFAULTTONULL);
    if (!remembered)
        zoom = false;
    HWND w = CreateWindowW(c.lpszClassName, L"Script Console Manager",
                           WS_POPUP | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX |
                               WS_CLIPCHILDREN,
                           std::max(0, (GetSystemMetrics(SM_CXSCREEN) - 1060) / 2),
                           std::max(0, (GetSystemMetrics(SM_CYSCREEN) - 670) / 2), 1060, 670,
                           nullptr, nullptr, instance, nullptr);
    if (!w)
        return 1;
    for (auto kind : {ICON_SMALL, ICON_BIG}) {
        auto size = GetSystemMetrics(kind == ICON_SMALL ? SM_CXSMICON : SM_CXICON);
        auto icon = LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, size, size, LR_SHARED);
        if (icon)
            SendMessageW(w, WM_SETICON, kind, (LPARAM)icon);
    }
    if (remembered) {
        WINDOWPLACEMENT wp{};
        wp.length = sizeof(wp);
        wp.showCmd = SW_HIDE;
        wp.rcNormalPosition = pos;
        SetWindowPlacement(w, &wp);
    }
    ShowWindow(w, minimized && !safeStart ? SW_SHOWMINNOACTIVE : zoom ? SW_SHOWMAXIMIZED : SW_SHOW);
    if (!IsIconic(w)) {
        render();
        status();
    }
    if (safeStart)
        warn(w, L"The last session ended unexpectedly. Autostart was skipped. Check for surviving "
                L"scripts before starting replacements.");
    if (!safeStart)
        schedule();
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
