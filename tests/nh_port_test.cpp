#include "nh_port/NhCore.h"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace NHP4;
static void feed(NH::C5Frame &frame,const char *s) {
    for(;*s;++s) frame.push(static_cast<unsigned char>(*s));
}
int main() {
    static Core core;
    static char b[6144];
    Metrics m;
    core.begin(0xA1234BCD);
    assert(capabilityCount>=16);
    {
        Reply out(b,sizeof b); assert(core.execute("NH CAPS",m,out));
        assert(strstr(b,"ZIGBEE/THREAD")); assert(strstr(b,"NFC | EXTERNAL / PENDING"));
        assert(strstr(b,"NEXUS | PARTIAL"));
    }
    {Reply out(b,sizeof b);assert(!core.execute("STATUS",m,out));}
    assert(c5Allowed("MESH ZB DEVICES"));assert(c5Allowed("MESH TH BR"));
    assert(c5Allowed("PING"));assert(c5Allowed("MESH STATUS"));assert(c5Allowed("4CAST 12345"));
    assert(!c5Allowed("MESH X 123 123 ZB ON"));assert(!c5Allowed("MESH START zb.scan"));
    assert(!c5Allowed("PING\nSTATUS"));assert(!c5Allowed("4CAST 1234"));assert(!c5Allowed("4CAST 123456"));
    assert(!c5Allowed("C5 REBOOT")); assert(!c5Allowed(nullptr));
    uint8_t ip[4]{};
    assert(privateTarget("192.168.1.2",ip)&&ip[3]==2);
    assert(privateTarget("172.31.2.9",ip));assert(privateTarget("10.1.2.3",ip));
    assert(!privateTarget("172.32.0.1",ip));assert(!privateTarget("8.8.8.8",ip));
    assert(!privateTarget("10.0.0.256",ip));assert(!privateTarget("10.0.0.0",ip));
    assert(!privateTarget("10.0.0.255",ip));assert(!privateTarget("10.0.0.1:2323",ip));
    assert(!privateTarget("10.0.0",ip));assert(!privateTarget("",ip));assert(!privateTarget(nullptr,ip));

    m.heap=12345; m.wifi=true; m.monotonicUs=1000000; core.tick(m);
    m.monotonicUs=1100000;core.tick(m);assert(core.journal.count==1);
    m.monotonicUs=1300000;m.bleActive=true;core.tick(m);assert(core.journal.count==2);
    m.bleActive=false;
    for(unsigned i=0;i<80;++i) {m.monotonicUs+=5000000;core.tick(m);}
    assert(core.journal.count==64&&core.journal.dropped==18);
    {Reply out(b,sizeof b);assert(core.execute("LAB EVIDENCE SNAPSHOT",m,out));
     assert(strstr(b,"BOOT=A1234BCD SNAP=1 COUNT=64 PAGES=8 DROPPED=18"));}
    const uint32_t frozen=core.journal.pageRow(1,0)->seq;
    m.monotonicUs+=5000000;core.tick(m);
    assert(core.journal.pageRow(1,0)->seq==frozen);
    {Reply out(b,sizeof b);assert(core.execute("LAB EVIDENCE PAGE 1",m,out));
     assert(strstr(b,"PAGE=1\nEV|"));}
    {Reply out(b,sizeof b);assert(core.execute("NH EVIDENCE PAGE 9",m,out));
     assert(strstr(b,"ERR evidence page 1-8"));}
    {Reply out(b,sizeof b);assert(core.execute("NH MEMORY",m,out));assert(strstr(b,"HEAP_FREE=12345"));}
    {Reply out(b,sizeof b);assert(core.execute("NH POWER",m,out));assert(strstr(b,"BATTERY_PCT=N/A"));}

    {Reply out(b,sizeof b);assert(core.execute("LAB EVIDENCE EXPORT",m,out));
     assert(strstr(b,"EDGE_EVIDENCE=1 BOOT=A1234BCD SNAP=2 COUNT=64 PAGES=8"));
     assert(strstr(b,"EDGE_EVIDENCE_END BOOT=A1234BCD SNAP=2 COUNT=64\n"));
     unsigned rows=0; for(const char *p=b;(p=strstr(p,"EV|"));p+=3)++rows;
     assert(rows==64);}
    {char small[128];Reply out(small,sizeof small);assert(core.execute("NH EVIDENCE EXPORT",m,out));
     assert(strstr(small,"ERR evidence export buffer too small"));}
    // Worst-case wire sizes stay below the 6144-byte response budget.
    {Reply out(b,sizeof b); NH::EvidenceRecord r{UINT64_MAX,UINT32_MAX,UINT32_MAX,UINT32_MAX,UINT32_MAX,UINT16_MAX,UINT16_MAX,UINT8_MAX,UINT8_MAX,UINT8_MAX};
     for(unsigned i=0;i<64;++i)Core::row(out,r);
     assert(out.used<=64*92);
     assert(out.capacity-out.used>200);}
    NH::C5Frame frame;
    frame.reset("1234abcd",true);
    feed(frame,"stray\r\n@C5 BEGIN 1234abcd\r\nPONG\r\n@C5 END 1234abcd\r\n");
    assert(frame.done&&!frame.error&&frame.pong&&!strcmp(frame.text,"PONG\n"));
    frame.reset("1234abcd",true);
    feed(frame,"@C5 BEGIN 1234abcd\nOK\n@C5 END 1234abcd\n");
    assert(!frame.done&&frame.error);
    frame.reset("1234abcd",false);
    feed(frame,"@C5 BEGIN 1234abcd\n@C5 END 1234abcd2\n");
    assert(frame.error);
    frame.reset("1234abcd",false);
    feed(frame,"@C5 BEGIN ffffffff\nPONG\n@C5 END ffffffff\n");
    assert(!frame.done&&!frame.begun);
    frame.reset("1234abcd",false);
    feed(frame,"@C5 BEGIN 1234abcd\n");
    for(unsigned j=0;j<20;++j){for(unsigned k=0;k<250;++k)frame.push('a');frame.push('\n');}
    feed(frame,"@C5 END 1234abcd\n");
    assert(frame.done&&frame.truncated&&frame.used==NH::C5Frame::OUT);
    frame.reset("1234abcd",false);
    feed(frame,"@C5 BEGIN 1234abcd\n");
    for(unsigned i=0;i<=NH::C5Frame::LINE;++i) frame.push('x');
    assert(frame.error);
    puts("NH portable feature tests PASS");
}
