#include "../src/nh_port/UplinkMirror.h"
#include <cassert>
#include <cstring>
#include <string>
using namespace NHUplink;
using NHLink::Display;
static std::string text(const Mirror& m,unsigned row){
 const char* p=nullptr;uint8_t n=0;assert(m.rowText(row,p,n));
 return std::string(p,n);
}
int main(){
 Mirror m;Display out{};
 // Nothing is published until the ADV asks for the optional stream.
 assert(!m.enabled());
 m.capture("HIZ> HELP\n",strlen("HIZ> HELP\n"));
 assert(!m.take(out));
 m.enable(true);
 // Enabling publishes the current bounded snapshot, then only changes.
 unsigned published=0;
 while(m.take(out))++published;
 assert(published==NHLink::MirrorRows);
 assert(text(m,1)=="HIZ> HELP");
 assert(text(m,2)==""&&text(m,4)=="");
 // Row 0 is the module status line, kept short and separate from output.
 assert(m.setStatus("MODULE 02 BLE",13));
 assert(m.take(out)&&out.row==0&&!strcmp(out.text,"MODULE 02 BLE"));
 assert(!m.take(out));
 // Only the four tail lines are mirrored, oldest first.
 const char* log="one\ntwo\nthree\nfour\nfive\nsix\n";
 assert(m.capture(log,strlen(log)));
 while(m.take(out)){
  if(out.row==1) assert(!strcmp(out.text,"three"));
  if(out.row==4) assert(!strcmp(out.text,"six"));
 }
 assert(text(m,1)=="three"&&text(m,2)=="four"&&text(m,3)=="five"&&text(m,4)=="six");
 // Repeating identical output publishes nothing.
 assert(!m.capture(log,strlen(log)));
 assert(!m.take(out));
 // Long lines are truncated, control bytes are neutralised, CRLF is stripped.
 std::string wide(80,'A');
 wide+="\r\n";
 assert(m.capture(wide.c_str(),wide.size()));
 assert(m.take(out)&&out.row==1);
 assert(out.length==NHLink::MirrorText);
 for(unsigned i=0;i<out.length;++i) assert(out.text[i]=='A');
 const char raw[]="a\tb\001c\n";
 assert(m.capture(raw,sizeof raw-1));
 bool saw=false;
 while(m.take(out)) if(out.row==1){saw=true;assert(!strcmp(out.text,"a?b?c"));}
 assert(saw);
 // A shorter tail clears the stale rows below it.
 assert(text(m,2)==""&&text(m,4)=="");
 // Every published row must satisfy the shared wire contract.
 Mirror wire;
 wire.enable(true);
 wire.capture("ok\n",3);
 wire.setStatus("MODULE 01 TERMINAL",18);
 uint8_t bytes[NHLink::RecordSize]{};
 while(wire.take(out)){
  NHLink::Record r{};r.kind=NHLink::RecordKind::Display;r.session=5;r.display=out;
  assert(NHLink::encodeRecord(r,bytes,sizeof bytes));
 }
 // Reset drops the session stream and requires a fresh enable.
 m.reset();
 assert(!m.enabled()&&text(m,0)==""&&text(m,4)=="");
 assert(!m.take(out));
}
