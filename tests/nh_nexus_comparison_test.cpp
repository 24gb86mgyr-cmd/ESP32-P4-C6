#include "nh_port/NexusComparison.h"
#include <cassert>
#include <cstdio>
int main(){
    NH1::Comparison prompt;
    uint32_t value=0;
    assert(!prompt.read(value)&&!prompt.active(0));
    prompt.show(0);
    const auto first=prompt.read(value);
    assert(first&&value==0&&prompt.active(first));
    prompt.clear();
    assert(!prompt.active(first)&&!prompt.read(value));
    prompt.show(0);
    const auto next=prompt.read(value);
    assert(next!=first&&prompt.active(next)&&!prompt.active(first));
    prompt.show(999999);
    assert(prompt.read(value)&&value==999999&&!prompt.active(next));
    prompt.show(1000000);
    assert(!prompt.read(value));
    puts("PASS numeric comparison, repeated code, cancellation and stale prompt");
}
