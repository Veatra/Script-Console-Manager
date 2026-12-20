// Portable profiles. Replace the settings file atomically and fail closed
// on malformed data so a partial file cannot start the wrong program.
#pragma once
#include "../build/toml.hpp"
#include <windows.h>
#include <set>
#include <map>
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
inline fs::path settingsPath() { return fs::path(folder()) / L"config.toml"; }
enum Launcher { Python, Program, Cmd };
enum Input { Disabled, Lines, Keys };
enum Display { Log, Dashboard, Discard };
enum Encoding { Automatic, Utf8, WindowsPage };
enum Follow { Smart, Always, Manual };
constexpr DWORD priorityClasses[] = {IDLE_PRIORITY_CLASS, BELOW_NORMAL_PRIORITY_CLASS,
                                     NORMAL_PRIORITY_CLASS, ABOVE_NORMAL_PRIORITY_CLASS,
                                     HIGH_PRIORITY_CLASS};
struct Profile {
    wstring name, path, args, dir, python = L"python.exe", affinity, stop, environment;
    int launcher = Python, mode = Lines, display = Log, encoding = Automatic, priority = 2,
        history = 1024, points = 11, grace = 8;
    int delay = 2, attempts = 5, order = 0;
    bool autostart = true, restart = true, highlight = true, ansi = true;
    unsigned color = 0x63ddb9;
    bool adapter() const { return launcher == Python && ansi; }
    bool command() const { return launcher == Cmd && path.empty(); }
    bool valid() const {
        return !name.empty() && name.size() <= 80 && color <= 0xffffff &&
               (command() ? !args.empty() : fs::path(path).is_absolute()) &&
               (dir.empty() || fs::path(dir).is_absolute()) &&
               (launcher != Python || !python.empty()) && path.find('"') == wstring::npos &&
               python.find('"') == wstring::npos && launcher >= Python && launcher <= Cmd &&
               mode >= Disabled && mode <= Keys && display >= Log && display <= Discard &&
               encoding >= Automatic && encoding <= WindowsPage && priority >= 0 && priority <= 4 &&
               history >= 16 && history <= 65536 && points >= 7 && points <= 32 && grace >= 1 &&
               grace <= 120 && delay >= 1 && delay <= 86400 && attempts >= 0 && attempts <= 100 &&
               order >= 0;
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
         showInput = true, caseSensitive = false, indicators = true, tray = false, bold = false,
         peakPrivate = false, peakWorking = false, privateWS = false, cpu = true, cpuTime = false,
         priority = false, affinity = false, io = false, restarts = false, exitCode = true;
    int rows = 2, refresh = 250, sample = 300, wheel = 3, follow = Smart, shade = 1, palette = 1,
        close = 0, stagger = 0;
    wstring face = L"Iosevka Fixed SS03";
    Profile defaults;
    bool valid() const {
        return rows >= 1 && rows <= 2 && refresh >= 1 && refresh <= 900000000 && sample >= 1 &&
               sample <= 900000 && wheel >= 1 && wheel <= 20 && stagger >= 0 &&
               stagger <= 900000000 && shade >= 0 && shade < 12 && palette >= 0 && palette < 4 &&
               follow >= 0 && follow < 3 && close >= 0 && close < 3 && !face.empty() &&
               face.size() < LF_FACESIZE && defaults.history >= 16 && defaults.history <= 65536 &&
               defaults.points >= 7 && defaults.points <= 32;
    }
};
inline Preferences prefs;
inline wstring configError;
struct LessName {
    bool operator()(const wstring &a, const wstring &b) const {
        return _wcsicmp(a.c_str(), b.c_str()) < 0;
    }
};
using Variables = std::map<wstring, wstring, LessName>;
inline Variables overrides(const wstring &s) {
    Variables vars;
    std::wistringstream stream(s);
    wstring line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty())
            continue;
        auto at = line.find('=');
        if (!at || at == wstring::npos || line.find('\r') != wstring::npos ||
            !vars.emplace(line.substr(0, at), line.substr(at + 1)).second)
            throw std::runtime_error("Environment needs one unique NAME=value per line.");
    }
    return vars;
}
// The same schema validates, reads and writes. Unknown keys fail closed so a
// misspelled autostart setting can never silently launch a script.
struct Section {
    toml::table &table;
    bool reading;
    std::string name;
    std::set<std::string> known;
    [[noreturn]] void error(const char *key, const char *reason) {
        auto n = table.get(key);
        throw std::runtime_error(
            name + "." + key + (n ? " (line " + std::to_string(n->source().begin.line) + ")" : "") +
            ": " + reason);
    }
    void finish() {
        for (auto &[key, node] : table)
            if (!known.count(std::string(key.str())))
                error(std::string(key.str()).c_str(), "unknown key");
    }
    template <class T> void scalar(const char *k, T &v, int lo = 0, int hi = INT_MAX) {
        known.insert(k);
        if (!reading) {
            table.insert(k, v);
            return;
        }
        auto n = table.get(k);
        if (!n)
            return;
        if constexpr (std::is_same_v<T, bool>) {
            if (!n->is_boolean())
                error(k, "expected true or false");
        } else if constexpr (std::is_same_v<T, int>) {
            if (!n->is_integer())
                error(k, "expected an integer");
        } else if (!n->is_string())
            error(k, "expected a string");
        auto x = n->value<T>();
        if (!x)
            error(k, "invalid value");
        if constexpr (std::is_same_v<T, int>) {
            if (*x < lo || *x > hi)
                error(k, ("expected " + std::to_string(lo) + " to " + std::to_string(hi)).c_str());
        }
        v = *x;
    }
    void str(const char *k, wstring &v) {
        auto s = utf8(v);
        scalar(k, s);
        if (s.find('\0') != s.npos || utf8(wide(s)) != s)
            error(k, "invalid text");
        if (reading)
            v = wide(s);
    }
    void pick(const char *k, int &v, std::initializer_list<const char *> names) {
        std::string s = names.begin()[v];
        scalar(k, s);
        auto it = std::find(names.begin(), names.end(), s);
        if (it == names.end())
            error(k, "unknown choice");
        v = int(it - names.begin());
    }
    void profile(Profile &p, const Profile *base = nullptr) {
        if (base) {
            str("name", p.name);
            str("path", p.path);
            str("arguments", p.args);
            str("working_directory", p.dir);
            str("affinity_hex", p.affinity);
            str("stop_command", p.stop);
            scalar("startup_order", p.order);
            std::ostringstream hex;
            hex << std::hex << std::setfill('0') << std::setw(6) << p.color;
            auto code = hex.str();
            scalar("tab_color", code);
            if (code.size() != 6 || code.find_first_not_of("0123456789abcdefABCDEF") != code.npos)
                error("tab_color", "expected RRGGBB");
            p.color = std::stoul(code, nullptr, 16);
            known.insert("environment");
            if (reading) {
                if (auto n = table.get("environment")) {
                    if (!n->is_table())
                        error("environment", "expected a table of strings");
                    for (auto &[k, val] : *n->as_table()) {
                        auto v = val.value<std::string>();
                        if (!v || k.str().empty() ||
                            k.str().find_first_of("=\r\n\0", 0, 4) != std::string_view::npos ||
                            v->find_first_of("\r\n\0", 0, 3) != v->npos)
                            error("environment", "invalid name or value");
                        p.environment += wide(std::string(k.str())) + L"=" + wide(*v) + L"\r\n";
                    }
                    overrides(p.environment);
                }
            } else if (!p.environment.empty()) {
                toml::table env;
                for (auto &[key, val] : overrides(p.environment))
                    env.insert(utf8(key), utf8(val));
                table.insert("environment", std::move(env));
            }
        }
        str("interpreter", p.python);
        pick("launcher", p.launcher, {"python", "executable", "cmd"});
        pick("input", p.mode, {"disabled", "line", "key"});
        pick("display", p.display, {"log", "dashboard", "discard"});
        pick("encoding", p.encoding, {"auto", "utf8", "windows"});
        pick("priority", p.priority, {"idle", "below_normal", "normal", "above_normal", "high"});
        scalar("ansi_adapter", p.ansi);
        scalar("autostart", p.autostart);
        scalar("restart_on_failure", p.restart);
        scalar("highlight_errors", p.highlight);
        scalar("restart_delay_seconds", p.delay, 1, 86400);
        scalar("max_restart_attempts", p.attempts, 0, 100);
        scalar("stop_timeout_seconds", p.grace, 1, 120);
        scalar("history_kib", p.history, 16, 65536);
        scalar("font_points", p.points, 7, 32);
        if (base && !reading) {
            toml::table fallback;
            auto b = *base;
            Section{fallback, false, "defaults"}.profile(b);
            for (auto &[k, n] : fallback)
                if (table[k.str()] == fallback[k.str()])
                    table.erase(k.str());
        }
        finish();
        if (base && !p.valid())
            error("path",
                  "check script name, absolute file and working paths, interpreter or CMD command");
        DWORD_PTR mask;
        if (!p.mask(mask))
            error("affinity_hex", "unavailable logical CPU or invalid mask");
    }
};
inline void settings(toml::table &root, Preferences &n, vector<Profile> &list, bool &mini,
                     bool read) {
    for (auto &[k, v] : root)
        if (k != "manager" && k != "appearance" && k != "statistics" && k != "defaults" &&
            k != "scripts")
            throw std::runtime_error("Unknown configuration section: " + std::string(k.str()));
    auto section = [&](const char *name) {
        if (!root.contains(name))
            root.insert(name, toml::table{});
        auto t = root[name].as_table();
        if (!t)
            throw std::runtime_error(std::string(name) + " must be a table");
        return Section{*t, read, name};
    };
    auto m = section("manager");
    m.scalar("start_minimized", mini);
    m.scalar("tray", n.tray);
    m.scalar("show_input", n.showInput);
    m.scalar("case_sensitive", n.caseSensitive);
    m.scalar("unread_indicators", n.indicators);
    m.scalar("tab_rows", n.rows, 1, 2);
    m.scalar("wheel_lines", n.wheel, 1, 20);
    m.scalar("output_batch_ms", n.refresh, 1, 900000000);
    m.scalar("startup_delay_ms", n.stagger, 0, 900000000);
    m.pick("follow", n.follow, {"smart", "always", "disabled"});
    m.pick("close", n.close, {"ask", "minimize", "shutdown"});
    m.finish();
    auto a = section("appearance");
    a.scalar("background", n.shade, 0, 11);
    a.str("font", n.face);
    a.scalar("bold", n.bold);
    a.pick("palette", n.palette, {"classic", "vivid", "bright", "contrast"});
    a.finish();
    auto t = section("statistics");
    t.scalar("refresh_seconds", n.sample, 1, 900000);
    t.scalar("private_bytes", n.privateBytes);
    t.scalar("private_working_set", n.privateWS);
    t.scalar("working_set", n.working);
    t.scalar("peak_private", n.peakPrivate);
    t.scalar("peak_working_set", n.peakWorking);
    t.scalar("uptime", n.uptime);
    t.scalar("pid", n.showPid);
    t.scalar("input_mode", n.mode);
    t.scalar("cpu_percent", n.cpu);
    t.scalar("cpu_time", n.cpuTime);
    t.scalar("priority", n.priority);
    t.scalar("affinity", n.affinity);
    t.scalar("io_bytes", n.io);
    t.scalar("restarts", n.restarts);
    t.scalar("last_exit_code", n.exitCode);
    t.finish();
    section("defaults").profile(n.defaults);
    if (!n.valid())
        throw std::runtime_error("Invalid appearance.font or manager defaults");
    if (!root.contains("scripts"))
        root.insert("scripts", toml::array{});
    auto scripts = root["scripts"].as_array();
    if (!scripts || scripts->size() > 64 || list.size() > 64)
        throw std::runtime_error("Use up to 64 [[scripts]] tables");
    if (read)
        list.assign(scripts->size(), n.defaults);
    for (size_t i = 0; i < list.size(); ++i) {
        if (!read)
            scripts->push_back(toml::table{});
        auto item = scripts->get(i)->as_table();
        if (!item)
            throw std::runtime_error("Expected [[scripts]] table");
        Section{*item, read, "scripts[" + std::to_string(i + 1) + "]"}.profile(list[i],
                                                                               &n.defaults);
    }
}
inline bool save(const fs::path &path, vector<Profile> list, bool minimized) {
    auto tmp = path;
    tmp += L".new";
    try {
        toml::table root;
        settings(root, prefs, list, minimized, false);
        if (list.empty())
            root.erase("scripts");
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << "# Script Console Manager 1.2.1 | UTF-8. Edit while closed. Use single quotes for "
               "Windows paths.\n"
               "# Lower startup_order runs first. Ties use tab order. Empty affinity_hex inherits "
               "Windows defaults.\n"
               "# Each [[scripts]] inherits omitted [defaults] keys. history_kib also limits rows "
               "to KiB x 16.\n"
               "# Input: disabled, line, key. Display: log, dashboard, discard. Encoding: auto, "
               "utf8, windows.\n"
               "# Environment overrides are plain text. Keep secrets outside this file.\n\n"
            << root << "\n";
        out.close();
        if (!out || fs::file_size(tmp) > 4194304 ||
            !MoveFileExW(tmp.c_str(), path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot replace config.toml. Check folder permissions and "
                                     "file size (4 MiB maximum).");
        return true;
    } catch (const std::exception &e) {
        configError = wide(e.what());
        DeleteFileW(tmp.c_str());
        return false;
    }
}
inline bool load(const fs::path &path, vector<Profile> &list, bool &minimized) {
    try {
        if (!fs::exists(path))
            return save(path, {}, minimized);
        if (fs::file_size(path) > 4194304)
            throw std::runtime_error("config.toml exceeds 4 MiB.");
        std::ifstream in(path, std::ios::binary);
        if (!in)
            throw std::runtime_error("Cannot open config.toml");
        auto root = toml::parse(in);
        Preferences n;
        vector<Profile> items;
        bool mini = false;
        settings(root, n, items, mini, true);
        prefs = n;
        list.swap(items);
        minimized = mini;
        return true;
    } catch (const toml::parse_error &e) {
        configError = L"Line " + to_wstring(e.source().begin.line) + L", column " +
                      to_wstring(e.source().begin.column) + L": " +
                      wide(std::string(e.description()));
    } catch (const std::exception &e) {
        configError = wide(e.what());
    }
    return false;
}
} // namespace svm
