// windows.cpp 1.1.0 | Real detached child and profile tests with synthetic data.
#include "../src/process.hpp"
#include <cassert>
#include <iostream>
using namespace svm;
std::string plain(Run &r) {
    std::lock_guard<std::mutex> guard(r.lock);
    std::string text;
    for (auto &line : r.screen.snapshot()) {
        for (size_t j = 0; j < line.size(); ++j)
            text += line[j].ch < 128 ? char(line[j].ch) : '?';
        text += '\n';
    }
    return text;
}
void until(Run &r, const char *token) {
    for (int i = 0; i < 400; ++i) {
        if (plain(r).find(token) != std::string::npos)
            return;
        Sleep(25);
    }
    std::cerr << "Missing " << token << " in " << plain(r).substr(0, 2000) << std::endl;
    std::abort();
}
int wmain(int argc, wchar_t **argv) {
    assert(argc == 3);
    Profile p;
    p.name = L"Testing \u03bb";
    p.path = argv[1];
    p.python = argv[2];
    p.args = L"colors \"two words\"";
    p.priority = 1;
    auto config = fs::path(folder()) / L"roundtrip.txt";
    assert(save(config, {p}, true));
    vector<Profile> list;
    bool mini = false;
    assert(load(config, list, mini) && mini && list.size() == 1 && list[0].name == p.name &&
           list[0].args == p.args);
    {
        std::ofstream f(config);
        f << "[manager]\noutput_batch_ms=900000000\n[statistics]\nrefresh_seconds=900000\n["
             "defaults]\nhistory_kib=512\n[[scripts]]\nname='test'\npath='C:\\hello.py'\n";
    }
    assert(load(config, list, mini) && list[0].history == 512 && prefs.refresh == 900000000 &&
           prefs.sample == 900000);
    {
        std::ofstream f(config);
        f << "[manager]\noutput_batch_ms=900000001\n";
    }
    assert(!load(config, list, mini) && configError.find(L"output_batch_ms") != wstring::npos &&
           list.size() == 1);
    fs::remove(config);
    DWORD_PTR allowed, system;
    assert(GetProcessAffinityMask(GetCurrentProcess(), &allowed, &system));
    std::wostringstream mask;
    mask << std::hex << (allowed & (~allowed + 1));
    p.affinity = mask.str();
    Run a, b;
    assert(a.start(nullptr, p).empty());
    p.mode = Keys;
    p.display = Dashboard;
    p.args = L"keys";
    assert(b.start(nullptr, p).empty());
    until(b, "Press M");
    until(a, "Orange");
    until(a, "GREEN");
    {
        std::lock_guard<std::mutex> guard(a.lock);
        bool hasGreen = false;
        for (auto &row : a.screen.snapshot())
            if (row.size() && row[0].ch == 'G' && row[0].style.fg == palette(10))
                hasGreen = true;
        assert(hasGreen);
    }
    assert(GetPriorityClass(a.process) == BELOW_NORMAL_PRIORITY_CLASS);
    DWORD_PTR affinity;
    assert(GetProcessAffinityMask(a.process, &affinity, &system) &&
           affinity == (allowed & (~allowed + 1)));
    assert(a.send("test\n"));
    until(a, "ECHO test");
    assert(b.send("m"));
    until(b, "KEY 6d");
    assert(plain(b).find("Orange") == std::string::npos);
    assert(a.send("wait\n"));
    until(a, "ECHO wait");
    a.requestStop();
    until(a, "INTERRUPTED");
    assert(b.send("q"));
    until(b, "KEY 71");
    for (int i = 0; i < 100 && (!a.done || !b.done); i++)
        Sleep(50);
    assert(a.done && b.done && a.exitCode == 0 && b.exitCode == 0);
    Run c;
    p.ansi = false;
    p.mode = Disabled;
    p.args = L"fail";
    assert(c.start(nullptr, p).empty());
    for (int i = 0; i < 100 && !c.done; i++)
        Sleep(50);
    assert(c.done && c.exitCode == 7);
    Profile cmd;
    cmd.launcher = Cmd;
    cmd.name = L"Shell";
    cmd.args = L"echo %SVM_TEST%";
    cmd.environment = L"SVM_TEST=Hello_Windows";
    Run d;
    assert(d.start(nullptr, cmd).empty());
    until(d, "Hello_Windows");
    cmd.display = Discard;
    cmd.args = L"for /L %i in (1,1,10000) do @echo xyz123";
    Run e;
    assert(e.start(nullptr, cmd).empty());
    for (int i = 0; i < 300 && !e.done; ++i)
        Sleep(25);
    assert(e.done && !e.exitCode && e.screen.bytes() == 0);
    std::cout << "Windows profile, pipe, shutdown and keyboard tests passed\n";
    return 0;
}
