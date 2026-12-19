// Visible rows only. Positions are code-point offsets, including one separator
// per row. The UI owns this snapshot and never holds a pipe lock while painting.
#pragma once
#include "ui.hpp"
#include <usp10.h>
#include <windowsx.h>
namespace svm {
extern bool paused;
void status();
inline void freeze() {
    if (!paused) {
        paused = true;
        status();
    }
}
struct View {
    std::deque<Line> lines;
    vector<int> offsets;
    int anchor = 0, caret = 0, left = 0, top = 0, maxCols = 0, total = 0;
    int cols = 1, rows = 1, width = 0, height = 0, cw = 8, ch = 18, points = 0;
    int drag = 0, grab = 0, wheel = 0;
    bool match = false, highlight = true;
    HFONT faces[16]{};
    void setFont(int n) {
        if (points == n)
            return;
        points = n;
        for (int k = 0; k < 16; k++) {
            if (faces[k])
                DeleteObject(faces[k]);
            faces[k] = CreateFontW(-MulDiv(n, 96, 72), 0, 0, 0, k & 1 ? FW_BOLD : FW_NORMAL, k & 2,
                                   k & 4, k & 8, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY,
                                   FIXED_PITCH, L"Consolas");
        }
        auto dc = GetDC(output);
        auto old = SelectObject(dc, faces[0]);
        TEXTMETRICW tm{};
        GetTextMetricsW(dc, &tm);
        cw = std::max(1, int(tm.tmAveCharWidth));
        ch = std::max(1, int(tm.tmHeight + 2));
        SelectObject(dc, old);
        ReleaseDC(output, dc);
    }
    int extent(bool horiz) const {
        return std::max(0, horiz ? maxCols - cols : int(lines.size()) - rows);
    }
    void update() {
        RECT r;
        GetClientRect(output, &r);
        width = r.right;
        height = r.bottom;
        cols = std::max(1, (width - 20) / cw);
        rows = std::max(1, (height - 16) / ch);
        left = std::clamp(left, 0, extent(true));
        top = std::clamp(top, 0, extent(false));
        InvalidateRect(output, nullptr, FALSE);
    }
    void show(std::deque<Line> data, int size, bool errors, bool follow) {
        lines = std::move(data);
        highlight = errors;
        setFont(size);
        offsets.clear();
        total = maxCols = anchor = caret = 0;
        match = false;
        for (auto &line : lines) {
            offsets.push_back(total);
            maxCols = std::max(maxCols, int(line.size()));
            total += int(line.size()) + 1;
        }
        if (total)
            --total;
        update();
        if (follow)
            top = extent(false);
    }
    void message(const wstring &text) {
        std::deque<Line> data(1);
        for (auto c : text)
            if (c == '\n')
                data.emplace_back();
            else if (c != '\r')
                data.back().push_back({char32_t(c), {}});
        left = top = 0;
        show(std::move(data), 11, false, false);
    }
    static void append(wstring &s, unsigned c) {
        if (c <= 65535)
            s += wchar_t(c);
        else {
            c -= 65536;
            s += wchar_t(0xd800 + (c >> 10));
            s += wchar_t(0xdc00 + (c & 1023));
        }
    }
    wstring text(int a, int b) const {
        wstring s;
        for (size_t i = 0; i < lines.size(); ++i) {
            int start = offsets[i], end = start + int(lines[i].size());
            if (start >= b)
                break;
            if (end < a)
                continue;
            for (int j = std::max(a, start); j < std::min(end, b); ++j)
                append(s, lines[i][j - start].ch);
            if (end < b)
                s += L"\r\n";
        }
        return s;
    }
    void copy(bool all = false) {
        auto s = all ? text(0, total) : text(std::min(anchor, caret), std::max(anchor, caret));
        if (s.empty() || !OpenClipboard(output))
            return;
        size_t n = (s.size() + 1) * sizeof(wchar_t);
        auto mem = GlobalAlloc(GMEM_MOVEABLE, n);
        if (auto data = GlobalLock(mem)) {
            memcpy(data, s.c_str(), n);
            GlobalUnlock(mem);
            if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, mem))
                mem = nullptr;
        }
        if (mem)
            GlobalFree(mem);
        CloseClipboard();
    }
    void search(wstring term, bool prev) {
        if (term.empty()) {
            SetFocus(findBox);
            return;
        }
        auto fold = [](char32_t c) {
            return !prefs.caseSensitive && c < 65536 ? char32_t(towlower(wint_t(c))) : c;
        };
        std::u32string needle, hay;
        for (size_t i = 0; i < term.size(); ++i) {
            unsigned c = term[i];
            if (c >= 0xd800 && c <= 0xdbff && i + 1 < term.size() && term[i + 1] >= 0xdc00 &&
                term[i + 1] <= 0xdfff)
                c = 0x10000 + ((c - 0xd800) << 10) + term[++i] - 0xdc00;
            needle += fold(c);
        }
        for (auto &line : lines) {
            for (auto &cell : line)
                hay += fold(cell.ch);
            hay += '\n';
        }
        auto pos = prev ? hay.rfind(needle, size_t(std::min(anchor, caret)) - 1)
                        : hay.find(needle, std::max(anchor, caret));
        if (pos == hay.npos)
            pos = prev ? hay.rfind(needle) : hay.find(needle);
        if (pos == hay.npos) {
            MessageBeep(MB_OK);
            return;
        }
        freeze();
        anchor = int(pos);
        caret = anchor + int(needle.size());
        match = true;
        int row =
            int(std::upper_bound(offsets.begin(), offsets.end(), anchor) - offsets.begin()) - 1;
        top = row - rows / 2;
        left = anchor - offsets[row] - cols / 3;
        update();
    }
    int hit(int x, int y) const {
        if (lines.empty())
            return 0;
        int i = std::clamp(top + (y - 4) / ch, 0, int(lines.size()) - 1);
        return offsets[i] + std::clamp(left + (x - 6 + cw / 2) / cw, 0, int(lines[i].size()));
    }
    RECT thumb(bool horizontal) const {
        int length = std::max(1, (horizontal ? width : height) - 12),
            visible = horizontal ? cols : rows;
        int range = extent(horizontal);
        int size = std::min(length, std::max(24, MulDiv(length, visible, visible + range)));
        int p = range ? MulDiv(horizontal ? left : top, length - size, range) : 0;
        return horizontal ? RECT{p, height - 7, p + size, height - 2}
                          : RECT{width - 7, p, width - 2, p + size};
    }
    void move(int x, int y) {
        if (drag == 1) {
            if (y < 0)
                --top;
            else if (y >= height)
                ++top;
            if (x < 0)
                --left;
            else if (x >= width)
                ++left;
            update();
            caret = hit(x, y);
        } else if (drag) {
            bool horiz = drag == 3;
            auto t = thumb(horiz);
            int travel = horiz ? width - 12 - t.right + t.left : height - 12 - t.bottom + t.top;
            if (travel > 0)
                (horiz ? left : top) = MulDiv((horiz ? x : y) - grab, extent(horiz), travel);
            update();
        }
    }
    void down(int x, int y) {
        SetFocus(output);
        SetCapture(output);
        bool h = y >= height - 10 && extent(true);
        if (h || (x >= width - 10 && extent(false))) {
            freeze();
            drag = h ? 3 : 2;
            auto r = thumb(h);
            int a = h ? r.left : r.top, b = h ? r.right : r.bottom, v = h ? x : y;
            grab = v >= a && v < b ? v - a : (b - a) / 2;
            move(x, y);
        } else {
            drag = 1;
            anchor = caret = hit(x, y);
            match = false;
            InvalidateRect(output, nullptr, FALSE);
        }
    }
    void draw(HDC dc) const {
        paint(dc, {0, 0, width, height}, field);
        SetBkMode(dc, TRANSPARENT);
        auto old = SelectObject(dc, faces[0]);
        for (int i = top; i < std::min(int(lines.size()), top + rows); ++i) {
            auto &line = lines[i];
            int y = 4 + (i - top) * ch;
            string prefix;
            if (highlight)
                for (auto &cell : line) {
                    if (prefix.size() >= 180)
                        break;
                    prefix += cell.ch < 128 ? char(cell.ch) : ' ';
                }
            bool error = prefix.find("ERROR") != string::npos ||
                         prefix.find("Traceback (") != string::npos ||
                         prefix.find("FATAL") != string::npos ||
                         prefix.find("Error:") != string::npos;
            auto style = [&](int j) {
                auto s = line[j].style;
                if (error && s.fg == ink)
                    s.fg = 0xff858d;
                int p = offsets[i] + j;
                if (p >= std::min(anchor, caret) && p < std::max(anchor, caret)) {
                    s.bg = match ? 0xe8c07a : 0x65ceba;
                    s.fg = 0x0e1c22;
                }
                return s;
            };
            int end = std::min(int(line.size()), left + cols);
            for (int j = left; j < end;) {
                int start = j;
                auto s = style(j);
                wstring run;
                bool unicode = false;
                do {
                    auto c = line[j++].ch;
                    append(run, c);
                    unicode |= c >= 128;
                    if (j == end)
                        break;
                    auto next = style(j);
                    if (next.fg != s.fg || next.bg != s.bg || next.flags != s.flags)
                        break;
                } while (true);
                int x = 6 + (start - left) * cw;
                RECT r{x, y, x + (j - start) * cw, y + ch};
                if (s.bg != paper)
                    paint(dc, r, rgb(s.bg));
                SelectObject(dc, faces[s.flags & 15]);
                SetTextColor(dc, rgb(s.fg));
                SCRIPT_STRING_ANALYSIS analysis = nullptr;
                if (unicode &&
                    SUCCEEDED(ScriptStringAnalyse(dc, run.data(), int(run.size()), 0, -1,
                                                  SSA_GLYPHS | SSA_FALLBACK, 0, nullptr, nullptr,
                                                  nullptr, nullptr, nullptr, &analysis))) {
                    ScriptStringOut(analysis, x, y + 1, ETO_CLIPPED, &r, 0, 0, FALSE);
                    ScriptStringFree(&analysis);
                } else
                    ExtTextOutW(dc, x, y + 1, ETO_CLIPPED, &r, run.c_str(), UINT(run.size()),
                                nullptr);
            }
        }
        SelectObject(dc, old);
        for (bool h : {false, true})
            if (extent(h))
                paint(dc, thumb(h), drag == (h ? 3 : 2) ? accent : RGB(75, 90, 104));
    }
};
inline View view;
inline LRESULT CALLBACK viewProc(HWND w, UINT m, WPARAM a, LPARAM b) {
    int x = GET_X_LPARAM(b), y = GET_Y_LPARAM(b);
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        auto dc = BeginPaint(w, &ps);
        auto mem = CreateCompatibleDC(dc);
        auto bmp = CreateCompatibleBitmap(dc, view.width, view.height);
        if (bmp && mem) {
            auto old = SelectObject(mem, bmp);
            view.draw(mem);
            BitBlt(dc, 0, 0, view.width, view.height, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
        } else
            view.draw(dc);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        view.draw((HDC)a);
        return 0;
    case WM_GETTEXT:
        if (a && b) {
            auto s = view.text(0, view.total);
            size_t n = std::min(size_t(a - 1), s.size());
            wmemcpy((wchar_t *)b, s.data(), n);
            ((wchar_t *)b)[n] = 0;
            return n;
        }
        return 0;
    case WM_GETTEXTLENGTH:
        return view.text(0, view.total).size();
    case WM_SIZE:
        if (output) {
            bool bottom = view.top == view.extent(false);
            view.update();
            if (bottom && !paused && prefs.follow)
                view.top = view.extent(false);
        }
        return 0;
    case WM_LBUTTONDOWN:
        view.down(x, y);
        return 0;
    case WM_MOUSEMOVE:
        if (view.drag) {
            if (view.drag == 1 && (a & MK_LBUTTON))
                freeze();
            view.move(x, y);
        }
        return 0;
    case WM_LBUTTONUP:
        if (view.drag) {
            view.move(x, y);
            ReleaseCapture();
        }
        return 0;
    case WM_CAPTURECHANGED:
        view.drag = 0;
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL: {
        bool horizontal = m == WM_MOUSEHWHEEL || (a & MK_SHIFT);
        if (!view.extent(horizontal))
            return 0;
        view.wheel += GET_WHEEL_DELTA_WPARAM(a);
        int delta = view.wheel / 120;
        view.wheel %= 120;
        if (delta) {
            freeze();
            (horizontal ? view.left : view.top) +=
                delta * prefs.wheel * (m == WM_MOUSEHWHEEL ? 1 : -1);
            view.update();
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (GetKeyState(VK_CONTROL) < 0 && a == 'C') {
            view.copy();
            return 0;
        }
        if (GetKeyState(VK_CONTROL) < 0 && a == 'A') {
            freeze();
            view.anchor = 0;
            view.caret = view.total;
            view.match = false;
            view.update();
            return 0;
        }
        if (a >= VK_PRIOR && a <= VK_DOWN) {
            freeze();
            if (a == VK_HOME)
                view.top = 0;
            if (a == VK_END)
                view.top = view.extent(false);
            if (a == VK_UP)
                --view.top;
            if (a == VK_DOWN)
                ++view.top;
            if (a == VK_LEFT)
                --view.left;
            if (a == VK_RIGHT)
                ++view.left;
            if (a == VK_PRIOR)
                view.top -= view.rows;
            if (a == VK_NEXT)
                view.top += view.rows;
            view.update();
            return 0;
        }
        break;
    case WM_COPY:
        view.copy();
        return 0;
    }
    return DefWindowProcW(w, m, a, b);
}
} // namespace svm
