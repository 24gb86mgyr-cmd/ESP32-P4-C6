#include "../src/nh_port/UplinkPairing.h"
#include <cassert>
#include <cstdio>
using NHUplink::PairingArm;
int main() {
    PairingArm p;
    assert(!p.armed(0) && !p.consume(0));
    p.armLocal(100); assert(p.armed(100));
    assert(p.consume(100)); assert(!p.consume(101));
    p.armLocal(1000); assert(p.armed(30999)); assert(!p.armed(31000));
    assert(!p.consume(31000));
    p.armLocal(2000); p.cancel(); assert(!p.consume(2001));
    p.armLocal(UINT32_MAX-100); assert(p.armed(10));
    assert(!p.armed(29900)); assert(!p.consume(29900));
    p.armLocal(40000); assert(p.consume(41000));
    puts("PASS local pairing: idle deny, one-shot, expiry boundary, cancellation, clock wrap, rearm");
}
