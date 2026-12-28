#pragma once
#include <atomic>
#include <cstdint>
namespace NH1 {
// Single host writer. A tap refers to a particular prompt, even when
// the next pairing attempt happens to show the same six digits.
class Comparison {
    std::atomic<uint32_t> sequence{0}, digits{0};
public:
    void clear() {
        if(sequence.load()&1u)sequence.fetch_add(1);
    }
    void show(uint32_t value) {
        clear();
        if(value>999999)return;
        digits=value;
        sequence.fetch_add(1);
    }
    uint32_t read(uint32_t &value) const {
        const uint32_t id=sequence.load();
        if(!(id&1u))return 0;
        value=digits.load();
        return id==sequence.load()?id:0;
    }
    bool active(uint32_t id) const {return (id&1u)&&sequence.load()==id;}
};
}
