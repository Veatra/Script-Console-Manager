// Selected-process counters. No service, PDH instance lookup or idle polling.
// Shared counters are read once. The optional working-set walk has its own cap.
#pragma once
#include "process.hpp"
namespace svm {
inline wstring decimal(double v) {
    wchar_t b[48];
    swprintf_s(b, 48, L"%.1f", v);
    return b;
}
inline wstring duration(ULONGLONG seconds) {
    wchar_t b[48];
    swprintf_s(b, 48, L"%llu:%02llu:%02llu", seconds / 3600, seconds / 60 % 60, seconds % 60);
    return b;
}
inline wstring volume(ULONGLONG bytes) {
    return bytes >= 1073741824 ? decimal(bytes / 1073741824.) + L" GiB"
           : bytes >= 1048576  ? decimal(bytes / 1048576.) + L" MiB"
                               : decimal(bytes / 1024.) + L" KiB";
}
inline wstring memory(SIZE_T bytes) { return decimal(double(bytes) / 1048576); }
inline wstring processPriority(HANDLE h) {
    auto p = GetPriorityClass(h);
    const wchar_t *labels[] = {L"Idle", L"Below", L"Normal", L"Above", L"High"};
    for (int i = 0; i < 5; i++)
        if (priorityClasses[i] == p)
            return labels[i];
    return p == REALTIME_PRIORITY_CLASS ? L"Realtime" : L"—";
}
struct Sample {
    ULONGLONG tick = 0, total = 0, nextWalk = 0;
    wstring usage = L"—", resident = L"—";
    void privatePages(HANDLE process, SIZE_T working, ULONGLONG now) {
        if (now < nextWalk)
            return;
        nextWalk = now + 180000;
        resident = L"—";
        SYSTEM_INFO info{};
        GetSystemInfo(&info);
        size_t count = working / info.dwPageSize + 1024;
        if (count > 131072)
            return;
        vector<ULONG_PTR> buffer(count + 1);
        auto ws = reinterpret_cast<PSAPI_WORKING_SET_INFORMATION *>(buffer.data());
        if (!QueryWorkingSet(process, ws, DWORD(buffer.size() * sizeof(ULONG_PTR))) ||
            ws->NumberOfEntries > count)
            return;
        SIZE_T n = 0;
        for (size_t i = 0; i < ws->NumberOfEntries; i++)
            if (!ws->WorkingSetInfo[i].Shared)
                ++n;
        resident = memory(n * info.dwPageSize);
    }
    wstring read(Run &run, ULONGLONG since) {
        HANDLE h = run.process;
        wstring s;
        auto add = [&](const wchar_t *key, const wstring &v) {
            s += L"\n" + wstring(key) + L" " + v;
        };
        auto now = GetTickCount64();
        PROCESS_MEMORY_COUNTERS_EX pm{};
        if ((prefs.privateBytes || prefs.privateWS || prefs.working || prefs.peakPrivate ||
             prefs.peakWorking) &&
            GetProcessMemoryInfo(h, (PROCESS_MEMORY_COUNTERS *)&pm, sizeof(pm))) {
            s += L"\nMEMORY · MiB";
            if (prefs.privateBytes)
                add(L"Private", memory(pm.PrivateUsage));
            if (prefs.privateWS) {
                privatePages(h, pm.WorkingSetSize, now);
                add(L"Priv.WS", resident);
            }
            if (prefs.working)
                add(L"RAM", memory(pm.WorkingSetSize));
            if (prefs.peakPrivate)
                add(L"PeakP", memory(pm.PeakPagefileUsage));
            if (prefs.peakWorking)
                add(L"PeakWS", memory(pm.PeakWorkingSetSize));
        }
        FILETIME created, exit, kernel, user;
        if ((prefs.cpu || prefs.cpuTime) && GetProcessTimes(h, &created, &exit, &kernel, &user)) {
            auto ticks = [](FILETIME f) {
                return (ULONGLONG(f.dwHighDateTime) << 32) + f.dwLowDateTime;
            };
            auto t = ticks(kernel) + ticks(user);
            if (!tick || now - tick >= 500) {
                if (tick && t >= total) {
                    SYSTEM_INFO sys{};
                    GetSystemInfo(&sys);
                    usage = decimal((t - total) / 100. / (now - tick) / sys.dwNumberOfProcessors) +
                            L"%";
                }
                tick = now;
                total = t;
            }
            if (prefs.cpu)
                add(L"CPU", usage);
            if (prefs.cpuTime)
                add(L"CPU time", duration(t / 10000000));
        }
        if (prefs.uptime)
            add(L"Uptime", duration((now - since) / 1000));
        if (prefs.priority)
            add(L"Priority", processPriority(h));
        if (prefs.affinity) {
            DWORD_PTR mask, system;
            if (GetProcessAffinityMask(h, &mask, &system)) {
                std::wostringstream out;
                out << std::hex << std::uppercase << mask;
                add(L"Mask", out.str());
            }
        }
        IO_COUNTERS io{};
        if (prefs.io && GetProcessIoCounters(h, &io))
            add(L"I/O",
                volume(io.ReadTransferCount + io.WriteTransferCount + io.OtherTransferCount));
        if (prefs.showPid)
            add(L"PID", to_wstring(run.pid));
        if (prefs.mode)
            add(L"Input", run.cfg.mode == Disabled ? L"Off"
                          : run.cfg.mode == Keys   ? L"Key"
                                                   : L"Line");
        return s;
    }
};
} // namespace svm
