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
 // Nothing is produced at all until the ADV explicitly opts in: no rows are
 // captured, no status is stored and nothing is publishable.
 assert(!m.authorized());
 assert(!m.capture("HIZ> HELP\n",strlen("HIZ> HELP\n")));
 assert(!m.setStatus("MODULE 02 BLE",13));
 assert(!m.take(out)&&text(m,1)=="");
 m.authorize(true);
 // Authorizing publishes a full snapshot of cleared rows, then only changes.
 unsigned published=0;
 while(m.take(out))++published;
 assert(published==NHLink::MirrorRows);
 assert(text(m,1)=="");
 assert(m.capture("HIZ> HELP\n",strlen("HIZ> HELP\n")));
 assert(m.take(out)&&out.row==1&&!strcmp(out.text,"HIZ> HELP"));
 assert(!m.take(out));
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
 wire.authorize(true);
 wire.capture("ok\n",3);
 wire.setStatus("MODULE 01 TERMINAL",18);
 uint8_t bytes[NHLink::RecordSize]{};
 while(wire.take(out)){
  NHLink::Record r{};r.kind=NHLink::RecordKind::Display;r.session=5;r.display=out;
  assert(NHLink::encodeRecord(r,bytes,sizeof bytes));
 }
 // A session boundary drops consent, content and pending rows together.
 m.reset();
 assert(!m.authorized()&&text(m,0)==""&&text(m,4)=="");
 assert(!m.take(out));
 assert(!m.capture("late\n",5));
 // Session A had output; session B must produce nothing before its own opt-in.
 Mirror b;
 b.authorize(true);
 assert(b.capture("A SECRET\n",9));
 unsigned aRows=0;
 while(b.take(out))++aRows;
 assert(aRows>0);
 b.reset();                       // A ends, B begins
 assert(!b.authorized());
 assert(!b.take(out));
 assert(!b.capture("B OUTPUT\n",9));
 assert(!b.take(out));
 b.authorize(true);               // B's explicit opt-in
 unsigned bRows=0;
 while(b.take(out)){assert(strncmp(out.text,"A SECRET",8));++bRows;}
 assert(bRows==NHLink::MirrorRows);
 // An empty terminal is an explicit clear of the output rows. Status stays.
 Mirror cleared;
 cleared.authorize(true);
 while(cleared.take(out)){}
 assert(cleared.setStatus("MODULE 01 TERMINAL",18));
 assert(cleared.take(out)&&out.row==0);
 assert(cleared.capture("HIZ> HELP\n",strlen("HIZ> HELP\n")));
 assert(cleared.take(out)&&out.row==1&&out.length>0);
 assert(cleared.capture("",0));
 bool clearedRow=false;
 while(cleared.take(out)){
  assert(out.row!=0);
  if(out.row==1){clearedRow=true;assert(out.length==0);}
 }
 assert(clearedRow&&text(cleared,0)=="MODULE 01 TERMINAL"&&text(cleared,1)=="");
 assert(!cleared.capture("",0));
 puts("PASS mirror: bounded rows, sanitization, per-session consent and snapshot");
}
