#pragma once
#include <algorithm>
#include <cstring>

// Arduino WiFiScan exposes an 8-bit result index. One entry per advertised name.
class NetworkList {
public:
    struct Row { char name[33]; int signal; };
    static constexpr unsigned pageSize = 8;
    void reset() { count = 0; }
    unsigned size() const { return count; }
    unsigned pages() const { return (count + pageSize - 1) / pageSize; }
    const Row &operator[](unsigned index) const { return rows[index]; }

    void add(const char *name, int signal) {
        if (!name || !*name || std::strlen(name) > 32) return;
        for (unsigned i=0; i<count; ++i) {
            if (std::strcmp(rows[i].name, name) == 0) {
                if (signal > rows[i].signal) rows[i].signal = signal;
                return;
            }
        }
        if (count == 256) return;
        std::strcpy(rows[count].name, name);
        rows[count++].signal = signal;
    }
    void sort() {
        std::sort(rows, rows + count, [](const Row &a, const Row &b) {
            if (a.signal != b.signal) return a.signal > b.signal;
            return std::strcmp(a.name,b.name) < 0;
        });
    }
private:
    Row rows[256];
    unsigned count = 0;
};
