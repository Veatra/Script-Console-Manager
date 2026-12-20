// Process and pipe lifetime. One independent reader per profile keeps draining
// when the window is minimized, paused or inside a modal dialog.
#pragma once
#include "profiles.hpp"
#include "screen.hpp"
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <psapi.h>
#include <thread>
namespace svm {
constexpr UINT OUTPUT = WM_APP + 10, EXITED = WM_APP + 11;
struct Handle {
    HANDLE h = nullptr;
    Handle() = default;
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    ~Handle() { reset(); }
    void reset(HANDLE v = nullptr) {
        if (h && h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
        h = v;
    }
    operator HANDLE() const { return h; }
};
inline wstring quote(const wstring &s) { return L"\"" + s + L"\""; }
inline vector<wchar_t> environment(const Profile &p, UINT cp) {
    auto vars = overrides(p.environment);
    if (p.launcher == Python)
        vars[L"PYTHONIOENCODING"] =
            (cp == CP_UTF8 ? wstring(L"utf-8") : L"cp" + to_wstring(cp)) + L":replace";
    auto block = GetEnvironmentStringsW();
    if (!block)
        return {};
    for (auto line = block; *line; line += wcslen(line) + 1) {
        auto eq = wcschr(line + 1, L'=');
        if (eq)
            vars.emplace(wstring(line, eq - line), eq + 1);
    }
    FreeEnvironmentStringsW(block);
    vector<wchar_t> result;
    for (auto &[key, value] : vars) {
        auto entry = key + L"=" + value;
        result.insert(result.end(), entry.begin(), entry.end());
        result.push_back(0);
    }
    result.push_back(0);
    return result;
}
struct Run {
    Profile cfg;
    Handle process, reader, writer, interrupt;
    DWORD pid = 0, exitCode = 0;
    HWND window = nullptr;
    std::mutex lock, inputLock;
    std::condition_variable cv;
    Screen screen;
    std::string queued;
    std::atomic<bool> endRead{false}, dirty{false}, done{false}, inputClosed{false},
        readFinished{false};
    bool eof = false;
    std::thread readThread, writeThread, waitThread;
    void notify() {
        if (!dirty.exchange(true))
            PostMessageW(window, OUTPUT, 0, 0);
    }
    std::atomic<DWORD> readerID{0}, writerID{0};
    static void cancel(DWORD id) {
        if (!id)
            return;
        Handle thread;
        thread.reset(OpenThread(THREAD_TERMINATE, FALSE, id));
        if (thread)
            CancelSynchronousIo(thread);
    }
    UINT page = CP_UTF8;
    std::string pendingBytes;
    // The UTF-8 parser already carries incomplete characters across reads.
    // For legacy double-byte pages only, hold back an unmatched lead byte.
    void decode(const char *buf, DWORD n) {
        if (page == CP_UTF8) {
            screen.feed(buf, n);
            return;
        }
        pendingBytes.append(buf, n);
        size_t used = 0;
        while (used < pendingBytes.size()) {
            if (IsDBCSLeadByteEx(page, BYTE(pendingBytes[used]))) {
                if (used + 1 == pendingBytes.size())
                    break;
                ++used;
            }
            ++used;
        }
        if (!used)
            return;
        wstring s(used, 0);
        int count =
            MultiByteToWideChar(page, 0, pendingBytes.data(), int(used), s.data(), int(s.size()));
        s.resize(count);
        screen.feed(utf8(s));
        pendingBytes.erase(0, used);
    }
    void readLoop() {
        readerID = GetCurrentThreadId();
        char buf[8192];
        DWORD n;
        while (!endRead && ReadFile(reader, buf, sizeof(buf), &n, nullptr) && n) {
            if (cfg.display == Discard)
                continue;
            {
                std::lock_guard<std::mutex> guard(lock);
                decode(buf, n);
            }
            notify();
        }
        {
            std::lock_guard<std::mutex> guard(lock);
            if (!pendingBytes.empty())
                screen.feed("\xef\xbf\xbd");
            screen.finish();
        }
        readFinished = true;
        notify();
    }
    void writeLoop() {
        writerID = GetCurrentThreadId();
        for (;;) {
            std::unique_lock<std::mutex> guard(inputLock);
            cv.wait(guard, [this] { return eof || !queued.empty(); });
            if (queued.empty())
                break;
            std::string data;
            data.swap(queued);
            guard.unlock();
            DWORD sent = 0;
            if (!WriteFile(writer, data.data(), DWORD(data.size()), &sent, nullptr) ||
                sent != data.size())
                break;
        }
        inputClosed = true;
        writer.reset();
    }
    bool send(const std::string &data, bool close = false) {
        std::lock_guard<std::mutex> guard(inputLock);
        if (eof || inputClosed || data.size() + queued.size() > 65536)
            return false;
        if (page != CP_UTF8 && !data.empty()) {
            auto s = wide(data);
            int size =
                WideCharToMultiByte(page, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
            if (!size || size + queued.size() > 65536)
                return false;
            std::string converted(size, 0);
            if (!WideCharToMultiByte(page, 0, s.data(), int(s.size()), converted.data(), size,
                                     nullptr, nullptr))
                return false;
            queued += converted;
        } else
            queued += data;
        eof = close;
        cv.notify_one();
        return true;
    }
    void requestStop() {
        if (!cfg.stop.empty())
            send(utf8(cfg.stop) + (cfg.mode == Keys ? "" : "\n"));
        else if (cfg.adapter()) {
            SetEvent(interrupt);
            // Wake a line-oriented input() that is blocked in ReadFile.
            if (cfg.mode != Keys)
                send("", true);
        } else
            send("", true);
    }
    void waitLoop() {
        WaitForSingleObject(process, INFINITE);
        GetExitCodeProcess(process, &exitCode);
        {
            std::lock_guard<std::mutex> guard(inputLock);
            eof = true;
            queued.clear();
            cv.notify_one();
        }
        // Descendants can retain a duplicate pipe handle. Allow a short tail drain,
        // then cancel pending IO without ever killing the descendant.
        for (int i = 0; i < 30 && (!readFinished || !inputClosed); ++i) {
            Sleep(10);
            if (i >= 10) {
                endRead = true;
                if (!readFinished)
                    cancel(readerID);
                if (!inputClosed)
                    cancel(writerID);
            }
        }
        done = true;
        PostMessageW(window, EXITED, 0, 0);
    }
    ~Run() {
        if (waitThread.joinable())
            waitThread.join();
        if (readThread.joinable())
            readThread.join();
        if (writeThread.joinable())
            writeThread.join();
    }
    // Returns an empty string on success. Never run user code until scheduling
    // constraints and all pipe readers are in place.
    wstring start(HWND target, const Profile &p) {
        window = target;
        cfg = p;
        screen.dashboard = p.display == Dashboard;
        screen.lineLimit = size_t(p.history) * 16;
        page = p.encoding == WindowsPage
                   ? GetACP()
                   : (p.encoding == Automatic && p.launcher == Cmd ? GetOEMCP() : CP_UTF8);
        screen.limit = p.history * 1024;
        DWORD_PTR mask = 0;
        if (!p.valid() || !p.mask(mask))
            return L"Invalid profile or unavailable CPU affinity.";
        std::error_code ec;
        if (!p.command() && !fs::is_regular_file(p.path, ec))
            return L"Script or program not found.";
        wstring dir = !p.dir.empty() ? p.dir
                      : p.command()  ? folder()
                                     : fs::path(p.path).parent_path().wstring();
        if (!fs::is_directory(dir, ec))
            return L"Working directory not found.";
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        Handle in, out;
        if (!CreatePipe(&reader.h, &out.h, &sa, 0) || !CreatePipe(&in.h, &writer.h, &sa, 0))
            return L"Cannot allocate pipes.";
        interrupt.reset(CreateEventW(&sa, TRUE, FALSE, nullptr));
        if (!interrupt || !SetHandleInformation(reader, HANDLE_FLAG_INHERIT, 0) ||
            !SetHandleInformation(writer, HANDLE_FLAG_INHERIT, 0))
            return L"Cannot initialize handles.";
        wstring exe = p.launcher == Program ? p.path : p.python;
        if (p.launcher == Cmd) {
            wchar_t sys[MAX_PATH]{};
            auto n = GetSystemDirectoryW(sys, MAX_PATH);
            if (!n || n >= MAX_PATH)
                return L"Cannot locate cmd.exe.";
            exe = wstring(sys) + L"\\cmd.exe";
        }
        if (!fs::path(exe).is_absolute()) {
            wchar_t resolved[32768];
            auto len = SearchPathW(nullptr, exe.c_str(), L".exe", 32768, resolved, nullptr);
            if (!len || len >= 32768)
                return L"Interpreter not found. Choose the full executable path.";
            exe = resolved;
        }
        wstring cmd = quote(exe);
        if (p.launcher == Python) {
            cmd += L" -u ";
            if (p.adapter()) {
                auto bridge = folder() + L"\\bridge.py";
                if (!fs::is_regular_file(bridge, ec))
                    return L"bridge.py is missing beside the manager.";
                cmd += quote(bridge) + L" " + to_wstring(reinterpret_cast<uintptr_t>(interrupt.h)) +
                       (p.mode == Keys ? L" keys " : L" lines ") + (p.ansi ? L"1 " : L"0 ");
            }
            cmd += quote(p.path);
        }
        if (p.launcher == Cmd) {
            // CMD consumes the outer pair with /S /C. Only the user's Arguments
            // field is shell syntax. Reject expansion in the chosen file path.
            if (p.path.find('%') != wstring::npos)
                return L"CMD paths containing % are unsupported.";
            cmd += L" /D /V:OFF /S /C \"" + (p.command() ? p.args : quote(p.path) + L" " + p.args) +
                   L"\"";
        } else if (!p.args.empty())
            cmd += L" " + p.args;
        if (cmd.size() > 32765)
            return L"Command line too long.";
        auto env = environment(p, page);
        if (env.empty())
            return L"Cannot copy the environment.";
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof(si);
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        si.StartupInfo.hStdInput = in;
        si.StartupInfo.hStdOutput = out;
        si.StartupInfo.hStdError = out;
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        vector<unsigned char> storage(bytes);
        si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if (!InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &bytes))
            return L"Cannot create handle list.";
        HANDLE handles[] = {in.h, out.h, interrupt.h};
        PROCESS_INFORMATION pi{};
        bool ok =
            UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                      handles, sizeof(handles), nullptr, nullptr) &&
            CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE,
                           EXTENDED_STARTUPINFO_PRESENT | DETACHED_PROCESS | CREATE_SUSPENDED |
                               CREATE_UNICODE_ENVIRONMENT | priorityClasses[p.priority],
                           env.data(), dir.c_str(), &si.StartupInfo, &pi);
        DWORD err = GetLastError();
        DeleteProcThreadAttributeList(si.lpAttributeList);
        if (!ok)
            return L"CreateProcess failed (Windows error " + to_wstring(err) + L").";
        process.reset(pi.hProcess);
        Handle thread;
        thread.reset(pi.hThread);
        pid = pi.dwProcessId;
        in.reset();
        out.reset();
        if (mask && !SetProcessAffinityMask(process, mask)) {
            TerminateProcess(process, 1);
            return L"Windows rejected this CPU affinity.";
        }
        try {
            readThread = std::thread(&Run::readLoop, this);
            writeThread = std::thread(&Run::writeLoop, this);
            waitThread = std::thread(&Run::waitLoop, this);
        } catch (...) {
            TerminateProcess(process, 1);
            send("", true);
            return L"Cannot allocate worker threads.";
        }
        if (ResumeThread(thread) == DWORD(-1)) {
            TerminateProcess(process, 1);
            return L"Failed to resume child.";
        }
        return {};
    }
};
} // namespace svm
