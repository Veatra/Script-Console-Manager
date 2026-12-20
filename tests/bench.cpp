// bench.cpp 1.0.0 | Compare parser plus history with the 1.1.0 header.
// Use identical input and ample budgets to retain the same number of rows.
#include "../build/old.hpp"
#include "../src/screen.hpp"
#include <iostream>
#include <ctime>
using namespace std;
template <class S> void test(string name, const string &input, int loops) {
    vector<double> times;
    size_t mem = 0;
    for (int k = 0; k < 7; k++) {
        S s;
        s.limit = 128 * 1024 * 1024;
        s.dashboard = true;
        if constexpr (is_same_v<S, svm::Screen>)
            s.lineLimit = 100000;
        auto start = clock();
        for (int i = 0; i < loops; i++)
            s.feed(input);
        times.push_back(1000. * (clock() - start) / CLOCKS_PER_SEC);
        if constexpr (is_same_v<S, svm::Screen>)
            mem = s.bytes();
        else {
            mem = 0;
            for (auto &l : s.lines)
                mem += sizeof(l) + l.capacity() * sizeof(baseline::Cell);
        }
    }
    sort(times.begin(), times.end());
    cout << name << " " << mem / 1024. << " KiB " << times[3] << " ms\n";
}
int main() {
    string row = "\033[32mOK\033[0m " + string(112, 'a') + "\n", burst, frame = "\033[H\033[2J";
    for (int i = 0; i < 25000; ++i)
        burst += row;
    for (int i = 0; i < 24; ++i)
        frame += row;
    for (auto &s : {burst, frame}) {
        int loops = s.size() > 5000 ? 1 : 1000;
        test<baseline::Screen>("old", s, loops);
        test<svm::Screen>("new", s, loops);
    }
}
