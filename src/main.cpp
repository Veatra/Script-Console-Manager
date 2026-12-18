// Script View Manager 1.0.0 | Dark, tabbed Win32 viewer for independent processes.
// Only the UI thread changes slots. Worker messages carry no pointers so stale
// notifications are harmless when a profile is removed or restarted.
#include "ui.hpp"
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
              Add = 106, Find = 107, Send = 108, Prev = 110, Next = 111, Status = 112, Tab = 500;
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
    int available = width - 188;
    int cols = std::max(2, available / 106);
    perPage = cols * 2;
    pageFirst = active < 0 ? 0 : active / perPage * perPage;
    int count = std::min(n - pageFirst, perPage);
    int rows = count > cols ? 2 : 1, top = 18 + rows * 39;
    for (int k = 0; k < 64; k++) {
        HWND b = item(Tab + k);
        if (k >= pageFirst && k < pageFirst + count) {
            int i = k - pageFirst;
            int w = std::min(201, available / std::max(1, std::min(cols, count)));
            position(b, 174 + (i % cols) * w, 12 + (i / cols) * 39, w - 4, 34);
            setText(b, profiles[k].name);
            ShowWindow(b, SW_SHOWNA);
        } else
            ShowWindow(b, SW_HIDE);
    }
    ShowWindow(item(Prev), n > perPage ? SW_SHOWNA : SW_HIDE);
    ShowWindow(item(Next), n > perPage ? SW_SHOWNA : SW_HIDE);
    position(output, 174, top, width - 188, height - top - 94);
    position(input, 174, height - 82, width - 277, 28);
    position(item(Send), width - 95, height - 82, 81, 28);
    position(item(Status), 174, height - 45, width - 188, 28);
    position(item(Settings), 14, height - 53, 144, 36);
    InvalidateRect(mainWindow, nullptr, TRUE);
}
void focusTab() {
    auto s = selected();
    SetFocus(s && s->live && s->run->cfg.input && s->run->cfg.mode != Keys ? input : output);
}
void status() {
    auto s = selected();
    bool live = s && s->live;
    bool line = live && s->run->cfg.input && s->run->cfg.mode != Keys && !s->stopping;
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
    setText(item(Pause), paused ? L"Resume view" : L"Pause view");
    wstring lineText = s ? s->state : L"No scripts configured";
    if (live) {
        auto &r = *s->run;
        lineText += L"   /   PID " + to_wstring(r.pid);
        PROCESS_MEMORY_COUNTERS_EX pm{};
        if (GetProcessMemoryInfo(r.process, (PROCESS_MEMORY_COUNTERS *)&pm, sizeof(pm)))
            lineText += L"   /   " + to_wstring(pm.WorkingSetSize >> 20) + L" MiB working set";
        lineText += !r.cfg.input         ? L"   /   Read only"
                    : r.cfg.mode == Keys ? L"   /   Hotkeys active in output"
                                         : L"   /   Line input";
    }
    if (paused)
        lineText += L"   /   View paused";
    setText(item(Status), lineText);
    if (live && !IsIconic(mainWindow))
        SetTimer(mainWindow, 3, 5000, nullptr);
    else
        KillTimer(mainWindow, 3);
}
struct Stream {
    const char *ptr;
    size_t left;
};
DWORD CALLBACK streamIn(DWORD_PTR cookie, LPBYTE dest, LONG len, LONG *got) {
    auto &c = *reinterpret_cast<Stream *>(cookie);
    *got = LONG(std::min<size_t>(c.left, len));
    memcpy(dest, c.ptr, *got);
    c.ptr += *got;
    c.left -= *got;
    return 0;
}
void render() {
    if (IsIconic(mainWindow) || paused)
        return;
    auto s = selected();
    if (!s || !s->run) {
        SetWindowTextW(output,
                       s ? s->state.c_str()
                         : L"Select Add script to create your first tab.\r\n\r\nChoose a Python "
                           L"file and enable Start with manager to run it on launch.");
        return;
    }
    auto &run = *s->run;
    std::deque<Line> lines;
    {
        std::lock_guard<std::mutex> guard(run.lock);
        lines = run.screen.lines;
    }
    auto data = rich(lines, run.cfg.points, run.cfg.highlight);
    Stream stream{data.data(), data.size()};
    EDITSTREAM es{};
    es.dwCookie = (DWORD_PTR)&stream;
    es.pfnCallback = streamIn;
    SendMessageW(output, WM_SETREDRAW, FALSE, 0);
    SendMessageW(output, EM_STREAMIN, SF_RTF, (LPARAM)&es);
    SendMessageW(output, EM_SETSEL, run.cfg.dashboard ? 0 : -1, run.cfg.dashboard ? 0 : -1);
    SendMessageW(output, WM_VSCROLL, run.cfg.dashboard ? SB_TOP : SB_BOTTOM, 0);
    SendMessageW(output, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(output, nullptr, TRUE);
}
void choose(int i) {
    if (auto old = selected())
        old->draft = value(input);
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
            s.state = L"Exited  /  code " + to_wstring(code);
            bool again = s.relaunch;
            if (!s.stopping && code && s.run->cfg.restart && !closing) {
                if (now - s.since > 60000)
                    s.failures = 0;
                auto delay = retryDelay(++s.failures);
                if (delay) {
                    s.retry = now + delay * 1000;
                    s.state += L"  /  retry in " + to_wstring(delay) + L" s";
                } else
                    s.state += L"  /  retry limit reached";
            }
            s.stopping = s.relaunch = false;
            if (again && !closing)
                launch(i);
            if (i == active)
                render();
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
void search() {
    auto term = value(findBox);
    if (term.empty()) {
        SetFocus(findBox);
        return;
    }
    CHARRANGE sel{};
    SendMessageW(output, EM_EXGETSEL, 0, (LPARAM)&sel);
    FINDTEXTEXW q{{sel.cpMax, -1}, term.data(), {}};
    auto found = [&] { return SendMessageW(output, EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&q) >= 0; };
    bool hit = found();
    if (!hit) {
        q.chrg.cpMin = 0;
        hit = found();
    }
    if (!hit) {
        MessageBeep(MB_OK);
        return;
    }
    paused = true;
    status();
    SendMessageW(output, EM_EXSETSEL, 0, (LPARAM)&q.chrgText);
    SendMessageW(output, EM_SCROLLCARET, 0, 0);
}
void action(int id) {
    if (id >= Tab && id < Tab + int(slots.size())) {
        choose(id - Tab);
        return;
    }
    auto s = selected();
    if (id == Add || id == Settings) {
        showSettings(id == Add ? -1 : active);
        return;
    }
    if (id == Find) {
        search();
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
void init(HWND w) {
    mainWindow = w;
    label(w, L"PROCESS", 15, 15, 144);
    button(w, L"Start", Start, 14, 46, 144);
    button(w, L"Stop", Stop, 14, 84, 144);
    button(w, L"Restart", Restart, 14, 122, 144);
    label(w, L"OUTPUT", 15, 176, 144);
    button(w, L"Pause view", Pause, 14, 205, 144);
    button(w, L"Clear", Clear, 14, 243, 144);
    findBox = edit(w, 109, 14, 292, 144);
    button(w, L"Find next", Find, 14, 324, 144);
    button(w, L"+   Add script", Add, 14, 379, 144);
    button(w, L"<", Prev, 14, 421, 68);
    button(w, L">", Next, 90, 421, 68);
    button(w, L"Settings", Settings, 14, 500, 144);
    for (int i = 0; i < 64; i++)
        button(w, L"", Tab + i, 0, 0, 1);
    output = control(w, MSFTEDIT_CLASS, L"", 120, 174, 56, 600, 370,
                     ES_MULTILINE | ES_READONLY | ES_NOHIDESEL | ES_AUTOHSCROLL | WS_VSCROLL |
                         WS_HSCROLL | WS_TABSTOP);
    if (!output) {
        warn(w, L"Windows RichEdit could not be loaded.");
        ExitProcess(1);
    }
    SendMessageW(output, EM_SETBKGNDCOLOR, 0, field);
    SendMessageW(output, EM_SETTARGETDEVICE, 0, 1);
    SendMessageW(output, EM_EXLIMITTEXT, 0, 2000000);
    SendMessageW(output, EM_SETUNDOLIMIT, 0, 0);
    CHARFORMAT2W fmt{};
    fmt.cbSize = sizeof(fmt);
    fmt.dwMask = CFM_COLOR | CFM_SIZE | CFM_FACE;
    fmt.crTextColor = fg;
    fmt.yHeight = 220;
    wcscpy_s(fmt.szFaceName, LF_FACESIZE, L"Consolas");
    SendMessageW(output, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&fmt);
    input = edit(w, 121, 174, 478, 500);
    button(w, L"Send", Send, 700, 478, 90);
    label(w, L"", 174, 520, 600, Status);
    slots.resize(profiles.size());
    choose(profiles.empty() ? -1 : 0);
}
LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)b)->ptMinTrackSize = {760, 565};
        return 0;
    case WM_CREATE:
        init(w);
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        return colors(m, a);
    case WM_DRAWITEM: {
        auto &d = *(DRAWITEMSTRUCT *)b;
        int i = int(d.CtlID) - Tab;
        if (i >= 0 && i < int(slots.size())) {
            auto &s = slots[i];
            drawButton(d, i == active,
                       s.live    ? accent
                       : s.retry ? RGB(245, 188, 100)
                                 : muted,
                       s.unread);
        } else
            drawButton(d);
        return TRUE;
    }
    case WM_SIZE:
        if (output) {
            if (a != SIZE_MINIMIZED) {
                layout();
                changes();
                if (auto s = selected())
                    s->unread = false;
                status();
                render();
            } else
                KillTimer(w, 3);
        }
        return 0;
    case WM_COMMAND:
        if (HIWORD(a) == BN_CLICKED)
            action(LOWORD(a));
        return 0;
    case OUTPUT:
        if (!IsIconic(w) && !renderPending) {
            renderPending = true;
            SetTimer(w, 1, 65, nullptr);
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
            search();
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
    LoadLibraryW(L"Msftedit.dll");
    back = CreateSolidBrush(bg);
    editor = CreateSolidBrush(field);
    auto makeFont = [](int weight) {
        return CreateFontW(-15, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY,
                           0, L"Segoe UI");
    };
    font = makeFont(FW_NORMAL);
    heavy = makeFont(FW_SEMIBOLD);
    WNDCLASSW c{};
    c.hInstance = instance;
    c.hbrBackground = back;
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    c.lpfnWndProc = settingsProc;
    c.lpszClassName = L"SVM.Settings";
    RegisterClassW(&c);
    c.lpfnWndProc = proc;
    c.lpszClassName = L"SVM.Main";
    RegisterClassW(&c);
    HWND w = CreateWindowW(c.lpszClassName, L"Script View Manager",
                           WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                           1060, 670, nullptr, nullptr, instance, nullptr);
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
