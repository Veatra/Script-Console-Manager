// Script View Manager 1.0.0 | Streaming terminal subset and bounded history.
// UTF-8 and control sequences can straddle pipe reads. Never dispatch OSC or
// interpret child output as markup, window commands or clipboard operations.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace svm {
using std::string;
constexpr int ink = 0xd6dfec, paper = 0x101419;
struct Style {
    int fg = ink, bg = paper, flags = 0;
};
struct Cell {
    char32_t ch = ' ';
    Style style;
};
using Line = std::vector<Cell>;
inline int palette(int i) {
    constexpr int table[] = {0x262b35, 0xf27781, 0x68d5a5, 0xecc673, 0x70aaff, 0xd590ed,
                             0x5ed5de, 0xd4d8e1, 0x8794a9, 0xff9096, 0x85ecb4, 0xffdc87,
                             0x94bfff, 0xe0b0ff, 0x96edff, 0xffffff};
    if (i < 16)
        return table[i];
    if (i >= 232)
        return (8 + (i - 232) * 10) * 0x10101;
    i -= 16;
    auto level = [](int n) { return n ? 55 + 40 * n : 0; };
    return level(i / 36) * 65536 + level(i / 6 % 6) * 256 + level(i % 6);
}
class Screen {
    enum State { Text, Escape, Csi, StringControl, EndString } state = Text;
    Style pen;
    unsigned pending = 0, cp = 0, minCP = 0;
    string control;
    size_t column = 0, cells = 0;
    static constexpr size_t maxWidth = 8192;
    void trim() {
        while (lines.size() > 1 &&
               (cells > limit || lines.size() > std::max<size_t>(64, limit / 24))) {
            cells -= lines.front().size();
            lines.pop_front();
        }
    }
    void newline() {
        lines.emplace_back();
        column = 0;
        trim();
    }
    void put(char32_t c) {
        if (column >= maxWidth)
            newline();
        auto &row = lines.back();
        if (column >= row.size()) {
            cells += column + 1 - row.size();
            row.resize(column + 1);
        }
        row[column++] = {c, pen};
        trim();
    }
    void execute(char op) {
        std::vector<int> args(1);
        for (char c : control) {
            if (c == ';')
                args.push_back(0);
            else if (c >= '0' && c <= '9')
                args.back() = std::min(9999, args.back() * 10 + c - '0');
            else
                return;
        }
        int a = args[0];
        if (op == 'J' && (a == 2 || a == 3)) {
            if (dashboard)
                clearRows();
            else if (column)
                newline();
        }
        if (op == 'H' || op == 'f') {
            column = args.size() > 1 ? std::max(0, args[1] - 1) : 0;
        }
        if (op == 'G')
            column = std::max(0, a - 1);
        if (op == 'K') {
            auto &row = lines.back();
            if (a == 2) {
                cells -= row.size();
                Line{}.swap(row);
                column = 0;
            } else if (a == 0 && column < row.size()) {
                cells -= row.size() - column;
                row.resize(column);
                if (row.capacity() > column * 4 + 128)
                    row.shrink_to_fit();
            } else if (a == 1)
                std::fill_n(row.begin(), std::min(column + 1, row.size()), Cell{});
        }
        if (op != 'm')
            return;
        for (size_t i = 0; i < args.size(); ++i) {
            int n = args[i];
            if (!n)
                pen = {};
            else if (n == 1)
                pen.flags |= 1;
            else if (n == 3)
                pen.flags |= 2;
            else if (n == 4)
                pen.flags |= 4;
            else if (n == 9)
                pen.flags |= 8;
            else if (n == 22)
                pen.flags &= ~1;
            else if (n == 23)
                pen.flags &= ~2;
            else if (n == 24)
                pen.flags &= ~4;
            else if (n == 29)
                pen.flags &= ~8;
            else if (n == 39)
                pen.fg = ink;
            else if (n == 49)
                pen.bg = paper;
            else if (n >= 30 && n <= 37)
                pen.fg = palette(n - 30);
            else if (n >= 40 && n <= 47)
                pen.bg = palette(n - 40);
            else if (n >= 90 && n <= 97)
                pen.fg = palette(n - 82);
            else if (n >= 100 && n <= 107)
                pen.bg = palette(n - 92);
            else if ((n == 38 || n == 48) && i + 1 < args.size()) {
                int &target = n == 38 ? pen.fg : pen.bg;
                int mode = args[++i];
                if (mode == 5 && i + 1 < args.size())
                    target = palette(std::min(255, args[++i]));
                if (mode == 2 && i + 3 < args.size()) {
                    target = 0;
                    for (int j = 0; j < 3; j++)
                        target = target * 256 + std::min(255, args[++i]);
                }
            }
        }
    }
    void byte(unsigned char c) {
        if (state == StringControl || state == EndString) {
            if (c == 7 || (state == EndString && c == '\\'))
                state = Text;
            else
                state = c == 27 ? EndString : StringControl;
            return;
        }
        if (state == Escape) {
            control.clear();
            state = c == '['                                         ? Csi
                    : (c == ']' || c == 'P' || c == '^' || c == '_') ? StringControl
                                                                     : Text;
            return;
        }
        if (state == Csi) {
            if (c >= 64 && c <= 126) {
                if (control.size() < 128)
                    execute(c);
                state = Text;
            } else if (control.size() < 128)
                control += char(c);
            return;
        }
        if (pending) {
            if ((c & 192) == 128) {
                cp = (cp << 6) | (c & 63);
                if (!--pending)
                    put(cp < minCP || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff) ? 0xfffd
                                                                                      : cp);
                return;
            }
            put(0xfffd);
            pending = 0;
        }
        if (c == 27)
            state = Escape;
        else if (c == '\r')
            column = 0;
        else if (c == '\n')
            newline();
        else if (c == '\b') {
            if (column)
                --column;
        } else if (c == '\t') {
            int count = 8 - column % 8;
            while (count--)
                put(' ');
        } else if (c >= 32 && c < 127)
            put(c);
        else if (c >= 194 && c <= 244) {
            pending = c < 224 ? 1 : c < 240 ? 2 : 3;
            cp = c & (63 >> pending);
            minCP = pending == 1 ? 128 : pending == 2 ? 2048 : 65536;
        } else if (c >= 128)
            put(0xfffd);
    }

  public:
    std::deque<Line> lines{Line{}};
    size_t limit = 65536;
    bool dashboard = false;
    void clearRows() {
        lines.clear();
        lines.emplace_back();
        column = cells = 0;
    }
    void feed(const char *p, size_t n) {
        while (n--)
            byte(static_cast<unsigned char>(*p++));
    }
    void feed(const string &s) { feed(s.data(), s.size()); }
    void finish() {
        if (pending)
            put(0xfffd);
        pending = 0;
        state = Text;
        pen = {};
    }
};
// A single RichEdit surface provides selection, shaping, fallback fonts and
// search. Bound the color table even for streams of random RGB codes.
inline string rich(const std::deque<Line> &lines, int points, bool highlight) {
    std::map<int, int> colors;
    string table = "{\\colortbl ;", body;
    auto id = [&](int c) {
        auto it = colors.find(c);
        if (it != colors.end())
            return it->second;
        if (colors.size() >= 2048)
            return 1;
        int idx = int(colors.size()) + 1;
        colors[c] = idx;
        table += "\\red" + std::to_string(c >> 16) + "\\green" + std::to_string(c >> 8 & 255) +
                 "\\blue" + std::to_string(c & 255) + ";";
        return idx;
    };
    id(ink);
    id(paper);
    Style prev{-1, -1, -1};
    auto unit = [&](unsigned u) { body += "\\u" + std::to_string(int(int16_t(u))) + "?"; };
    bool first = true;
    for (auto &line : lines) {
        if (!first)
            body += "\\par ";
        first = false;
        string prefix;
        if (highlight)
            for (auto &cell : line) {
                if (prefix.size() >= 180)
                    break;
                prefix += cell.ch < 128 ? char(cell.ch) : ' ';
            }
        bool error = prefix.find("ERROR") != string::npos ||
                     prefix.find("Traceback (") != string::npos ||
                     prefix.find("FATAL") != string::npos || prefix.find("Error:") != string::npos;
        for (auto cell : line) {
            auto s = cell.style;
            if (error && s.fg == ink)
                s.fg = 0xff858d;
            if (s.fg != prev.fg || s.bg != prev.bg || s.flags != prev.flags) {
                body +=
                    "\\cf" + std::to_string(id(s.fg)) + "\\highlight" + std::to_string(id(s.bg));
                body += (s.flags & 1 ? "\\b" : "\\b0");
                body += (s.flags & 2 ? "\\i" : "\\i0");
                body += (s.flags & 4 ? "\\ul" : "\\ulnone");
                body += (s.flags & 8 ? "\\strike " : "\\strike0 ");
                prev = s;
            }
            unsigned c = cell.ch;
            if (c < 128) {
                if (c == '{' || c == '}' || c == '\\')
                    body += '\\';
                body += char(c);
            } else if (c <= 65535)
                unit(c);
            else {
                c -= 65536;
                unit(0xd800 + (c >> 10));
                unit(0xdc00 + (c & 1023));
            }
        }
    }
    return "{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\fmodern Consolas;}}" + table + "}\\uc1\\f0\\fs" +
           std::to_string(points * 2) + " " + body + "}";
}
inline unsigned retryDelay(int failures) {
    return failures >= 1 && failures <= 5 ? 2u << unsigned(failures - 1) : 0;
}
} // namespace svm
