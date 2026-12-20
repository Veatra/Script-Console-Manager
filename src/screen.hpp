// Script Console Manager 1.2.1 | Streaming terminal subset and bounded history.
// UTF-8 and control sequences can straddle pipe reads. Never dispatch OSC or
// interpret child output as markup, window commands or clipboard operations.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <list>
#include <memory>
#include <map>
#include <string>
#include <vector>

namespace svm {
using std::string;
constexpr int ink = -1, paper = -2;
struct Style {
    bool operator==(const Style &b) const { return fg == b.fg && bg == b.bg && flags == b.flags; }
    int fg = ink, bg = paper, flags = 0;
};
struct Cell {
    char32_t ch = ' ';
    Style style;
};
// Finalized rows share immutable storage with the UI snapshot. Keep only the
// in-progress row mutable so carriage returns and erasures stay O(1) per cell.
using Row = std::vector<Cell>;
struct Line {
    struct Span {
        uint32_t first;
        Style style;
    };
    struct Data {
        std::vector<char32_t> text;
        std::vector<Span> spans;
    };
    std::shared_ptr<const Data> data;
    explicit Line(const Row &row) {
        if (row.empty())
            return;
        auto d = std::make_shared<Data>();
        d->text.reserve(row.size());
        for (auto &c : row) {
            if (d->spans.empty() || !(d->spans.back().style == c.style))
                d->spans.push_back({uint32_t(d->text.size()), c.style});
            d->text.push_back(c.ch);
        }
        data = std::move(d);
    }
    size_t size() const { return data ? data->text.size() : 0; }
    char32_t character(size_t i) const { return data->text[i]; }
    Cell operator[](size_t i) const {
        auto it = std::upper_bound(data->spans.begin(), data->spans.end(), i,
                                   [](size_t j, const Span &s) { return j < s.first; });
        return {character(i), std::prev(it)->style};
    }
    // Include list links and an allowance for the shared control block.
    size_t bytes() const {
        return sizeof(Line) + 2 * sizeof(void *) +
               (data ? sizeof(Data) + 32 + data->text.capacity() * sizeof(char32_t) +
                           data->spans.capacity() * sizeof(Span)
                     : 0);
    }
};

inline int palette(int i) {
    if (i < 16)
        return -16 - i;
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
    size_t column = 0, stored = 0;
    static constexpr size_t maxWidth = 8192;
    std::list<Line> history;
    Row row;
    void trim() {
        while (!history.empty() && (bytes() > limit || history.size() >= lineLimit)) {
            stored -= history.front().bytes();
            history.pop_front();
            ++first;
        }
    }
    void newline() {
        history.emplace_back(row);
        stored += history.back().bytes();
        if (row.capacity() > 512)
            Row{}.swap(row);
        else
            row.clear();
        column = 0;
        trim();
    }
    void put(char32_t c) {
        if (column >= std::min(maxWidth, limit / sizeof(Cell)))
            newline();
        if (column >= row.size()) {
            bool grows = column >= row.capacity();
            row.resize(column + 1);
            if (grows) {
                if (row.capacity() * sizeof(Cell) > limit)
                    Row(row).swap(row);
                trim();
            }
        }
        row[column++] = {c, pen};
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
            if (a == 2) {
                Row{}.swap(row);
                column = 0;
            } else if (a == 0 && column < row.size()) {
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
    size_t limit = 1024 * 1024, lineLimit = 16384;
    uint64_t first = 0;
    bool dashboard = false;
    size_t bytes() const { return stored + row.capacity() * sizeof(Cell); }
    std::vector<Line> snapshot() const {
        std::vector<Line> result;
        result.reserve(history.size() + 1);
        result.insert(result.end(), history.begin(), history.end());
        result.emplace_back(row);
        return result;
    }
    void clearRows() {
        first += history.size() + 1;
        history.clear();
        row.clear();
        column = stored = 0;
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
inline unsigned retryDelay(int failures, unsigned base = 2, int attempts = 5) {
    if (failures < 1 || failures > attempts)
        return 0;
    return unsigned(std::min<uint64_t>(86400, uint64_t(base) << std::min(failures - 1, 17)));
}
} // namespace svm
