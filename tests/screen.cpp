// screen.cpp 1.0.0 | Portable regression tests for the terminal model.
#include "../src/screen.hpp"
#include <cassert>
#include <iostream>
using namespace svm;
int main() {
    Screen t;
    t.feed("a\xe2");
    t.feed("\x94\x82\xf0\x9f");
    t.feed("\x98\x81");
    assert(t.lines[0][1].ch == 0x2502 && t.lines[0][2].ch == 0x1f601);
    t.feed("\r\n\x1b[38;5;");
    t.feed("208mO\x1b[48;2;1;2;3mA\x1b[0mB");
    auto &l = t.lines.back();
    assert(l.size() == 3 && l[0].style.fg == 0xff8700 && l[1].style.bg == 0x010203 &&
           l[2].style.fg == ink);
    t.feed("\r12\x1b[K");
    assert(l.size() == 2 && l[0].ch == '1');
    t.feed("\x1b]52;bad\x07\x1b[2Jnew");
    assert(t.lines.size() == 3);
    t.dashboard = true;
    t.feed("\x1b[H\x1b[2J{\\test}");
    assert(t.lines.size() == 1 && rich(t.lines, 11, true).find("\\{\\\\test\\}") != string::npos);
    t.feed("\r\n\x1b]52;no");
    t.feed("pe\x1b\\ok");
    assert(t.lines.back().size() == 2);
    t.feed("\xff");
    assert(t.lines.back().back().ch == 0xfffd);
    t.limit = 8192;
    t.feed(string(100000, 'x'));
    assert(t.lines.size() == 1 && t.lines.front().size() <= 8192);
    for (int i = 0; i < 10000; i++)
        t.feed("\n");
    assert(t.lines.size() <= 8192 / 24);
    assert(retryDelay(1) == 2 && retryDelay(5) == 32 && retryDelay(6) == 0);
    std::cout << "Screen and backoff checks passed\n";
}
