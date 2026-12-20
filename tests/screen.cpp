// screen.cpp 1.2.0 | Portable regression tests for the terminal model.
#include "../src/screen.hpp"
#include <cassert>
#include <iostream>
using namespace svm;
int main() {
    Screen t;
    t.feed("a\xe2");
    t.feed("\x94\x82\xf0\x9f");
    t.feed("\x98\x81");
    assert(t.snapshot()[0][1].ch == 0x2502 && t.snapshot()[0][2].ch == 0x1f601);
    t.feed("\r\n\x1b[38;5;");
    t.feed("208mO\x1b[48;2;1;2;3mA\x1b[0mB");
    auto l = t.snapshot().back();
    assert(l.size() == 3 && l[0].style.fg == 0xff8700 && l[1].style.bg == 0x010203 &&
           l[2].style.fg == ink);
    t.feed("\r12\x1b[K");
    l = t.snapshot().back();
    assert(l.size() == 2 && l[0].ch == '1');
    t.feed("\x1b]52;bad\x07\x1b[2Jnew");
    assert(t.snapshot().size() == 3);
    t.dashboard = true;
    t.feed("\x1b[H\x1b[2J{\\test}");
    assert(t.snapshot().size() == 1 && t.snapshot().front().size() == 7);
    t.feed("\r\n\x1b]52;no");
    t.feed("pe\x1b\\ok");
    assert(t.snapshot().back().size() == 2);
    t.feed("\xff");
    assert(t.snapshot().back()[2].ch == 0xfffd);
    t.limit = 128 * 1024;
    t.lineLimit = 2048;
    for (int k = 0; k < 200; k++) {
        t.feed(string(1000, 'x'));
        assert(t.bytes() <= t.limit);
    }
    auto frozen = t.snapshot();
    for (int i = 0; i < 10000; i++)
        t.feed("\n");
    assert(t.snapshot().size() <= 2048 && t.bytes() <= t.limit && frozen.back().size());
    t.clearRows();
    for (int i = 0; i < 20000; i++)
        t.feed("\x1b[32mx\x1b[0my");
    assert(t.bytes() <= t.limit);
    t.feed("\n\x1b[1;31mR\x1b[0mX\n");
    auto lines = t.snapshot();
    auto styled = lines[lines.size() - 2];
    assert(styled[0].style.fg == palette(1) && styled[0].style.flags == 1 &&
           styled[1].style.fg == ink);
    assert(retryDelay(90, 86400, 100) == 86400 && retryDelay(3, 5, 2) == 0);
    assert(retryDelay(1) == 2 && retryDelay(5) == 32 && retryDelay(6) == 0);
    std::cout << "Screen and backoff checks passed\n";
}
