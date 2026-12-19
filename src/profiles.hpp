// Per-user profiles. Replace the settings file atomically and fail closed
// on malformed data so a partial file cannot start the wrong program.
#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <shlobj.h>
#include <sstream>
#include <string>
#include <vector>
#include <windows.h>
namespace svm {
using std::to_wstring;
using std::vector;
using std::wstring;
namespace fs = std::filesystem;
inline std::string utf8(const wstring &s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    std::string b(n, 0);
    if (n)
        WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), b.data(), n, nullptr, nullptr);
    return b;
}
inline wstring wide(const std::string &b) {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, b.data(), int(b.size()), nullptr, 0);
    wstring s(n, 0);
    if (n)
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, b.data(), int(b.size()), s.data(), n);
    return s;
}
inline wstring folder() {
    wchar_t file[32768] = {};
    GetModuleFileNameW(nullptr, file, 32768);
    return fs::path(file).parent_path().wstring();
}
inline fs::path settingsPath() {
    wchar_t dir[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, dir)))
        return {};
    return fs::path(dir) / L"ScriptViewManager" / L"profiles.txt";
}
enum Mode { Lines, Keys, Direct, Program };
constexpr DWORD priorityClasses[] = {IDLE_PRIORITY_CLASS, BELOW_NORMAL_PRIORITY_CLASS,
                                     NORMAL_PRIORITY_CLASS, ABOVE_NORMAL_PRIORITY_CLASS,
                                     HIGH_PRIORITY_CLASS};
struct Profile {
    wstring name, path, args, dir, python = L"python.exe", affinity, stop;
    int mode = Lines, priority = 2, history = 128, points = 11, grace = 8;
    bool autostart = true, restart = true, dashboard = false, highlight = true, input = true;
    unsigned color = 0x63ddb9;
    bool ansi = true;
    bool valid() const {
        return color <= 0xffffff && !name.empty() && !path.empty() && mode >= 0 &&
               mode <= Program && priority >= 0 && priority <= 4 && history >= 8 &&
               history <= 512 && points >= 7 && points <= 32 && grace >= 1 && grace <= 120 &&
               (mode == Program || !python.empty()) && name.size() <= 80 &&
               path.find('"') == wstring::npos && python.find('"') == wstring::npos;
    }
    bool mask(DWORD_PTR &result) const {
        result = 0;
        if (affinity.empty())
            return true;
        if (affinity.size() > 16 ||
            affinity.find_first_not_of(L"0123456789abcdefABCDEF") != wstring::npos)
            return false;
        result = wcstoull(affinity.c_str(), nullptr, 16);
        DWORD_PTR allowed = 0, system = 0;
        return result && GetProcessAffinityMask(GetCurrentProcess(), &allowed, &system) &&
               !(result & ~allowed);
    }
};
struct Preferences {
    bool privateBytes = true, working = false, uptime = true, mode = true, showPid = false,
         showInput = true, caseSensitive = false, follow = true;
    int rows = 2, refresh = 100, sample = 5, wheel = 3, history = 128, points = 11;
    bool valid() const {
        return rows >= 1 && rows <= 2 && refresh >= 40 && refresh <= 2000 && sample >= 1 &&
               sample <= 120 && wheel >= 1 && wheel <= 20 && history >= 8 && history <= 512 &&
               points >= 7 && points <= 32;
    }
};
inline Preferences prefs;
inline bool save(const fs::path &path, const vector<Profile> &list, bool minimized) {
    if (path.empty() || !prefs.valid() || list.size() > 64)
        return false;
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    if (ec)
        return false;
    auto tmp = path;
    tmp += L".new";
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out << "SVM2 " << minimized << " " << list.size() << "\n";
    out << prefs.privateBytes << " " << prefs.working << " " << prefs.uptime << " " << prefs.mode
        << " " << prefs.showPid << " " << prefs.showInput << " " << prefs.caseSensitive << " "
        << prefs.follow << " " << prefs.rows << " " << prefs.refresh << " " << prefs.sample << " "
        << prefs.wheel << " " << prefs.history << " " << prefs.points << "\n";
    for (auto &p : list) {
        if (!p.valid())
            return false;
        for (auto s : {&p.name, &p.path, &p.args, &p.dir, &p.python, &p.affinity, &p.stop})
            out << std::quoted(utf8(*s)) << " ";
        out << p.mode << " " << p.priority << " " << p.history << " " << p.points << " " << p.grace
            << " " << p.autostart << " " << p.restart << " " << p.dashboard << " " << p.highlight
            << " " << p.input << " " << std::hex << std::setw(6) << std::setfill('0') << p.color
            << std::dec << " " << p.ansi << "\n";
    }
    out.close();
    return out.good() && MoveFileExW(tmp.c_str(), path.c_str(),
                                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
inline bool load(const fs::path &path, vector<Profile> &list, bool &minimized) {
    if (path.empty())
        return false;
    std::error_code ec;
    if (!fs::exists(path, ec))
        return !ec;
    if (fs::file_size(path, ec) > 4 * 1024 * 1024 || ec)
        return false;
    std::ifstream in(path, std::ios::binary);
    std::string header, s;
    int count;
    bool mini;
    if (!(in >> header >> mini >> count) || (header != "SVM1" && header != "SVM2") || count < 0 ||
        count > 64)
        return false;
    Preferences next;
    if (header == "SVM2" &&
        (!(in >> next.privateBytes >> next.working >> next.uptime >> next.mode >> next.showPid >>
           next.showInput >> next.caseSensitive >> next.follow >> next.rows >> next.refresh >>
           next.sample >> next.wheel >> next.history >> next.points) ||
         !next.valid()))
        return false;
    vector<Profile> items(count);
    for (auto &p : items) {
        for (auto dest : {&p.name, &p.path, &p.args, &p.dir, &p.python, &p.affinity, &p.stop}) {
            if (!(in >> std::quoted(s)) || s.find('\0') != std::string::npos)
                return false;
            *dest = wide(s);
            if (utf8(*dest) != s)
                return false;
        }
        if (!(in >> p.mode >> p.priority >> p.history >> p.points >> p.grace >> p.autostart >>
              p.restart >> p.dashboard >> p.highlight >> p.input) ||
            (header == "SVM2" && !(in >> std::hex >> p.color >> std::dec >> p.ansi)) || !p.valid())
            return false;
    }
    in >> std::ws;
    if (!in.eof())
        return false;
    list = std::move(items);
    prefs = next;
    minimized = mini;
    return true;
}
} // namespace svm
