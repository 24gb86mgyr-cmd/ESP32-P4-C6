#include "../src/nh_port/UplinkServerMailbox.h"
#include "../src/nh_port/UplinkKeyboard.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
using namespace NHLink;
using namespace NHUplink;
constexpr uint64_t id=42;
static Record key(uint32_t seq,Kind kind=Kind::Text,char c='H',uint64_t sid=id) {
    Record r{};r.kind=RecordKind::Input;r.session=sid;r.event={kind,seq,uint8_t(c)};return r;
}
static void pending(ServerMailbox& m) {
    uint32_t ip=0;
    assert(m.request(1));assert(m.claim(ip)&&ip==1);
    assert(m.publishOffer(id,123456));assert(m.acceptOffer(id));
}
static void active(ServerMailbox& m) {
    pending(m);assert(m.approve(id));assert(m.readySent(id));
}
struct TestEditor : Editor {
    std::string draft;std::vector<std::string> submitted;bool hidden=false;bool reject=false;
    bool available() const override{return true;}
    bool snapshot(char *out,size_t cap,size_t& cursor) const override{
        if(draft.size()>=cap)return false;
        memcpy(out,draft.c_str(),draft.size()+1);cursor=draft.size();return true;
    }
    void edit(const Event& e) override{if(e.kind==Kind::Text&&!reject)draft+=char(e.text);}
    void submit() override{submitted.push_back(draft);draft.clear();}
    void beginRemote() override{hidden=true;}
    void endRemote(bool clear) override{if(clear)draft.clear();hidden=false;}
    void present(SessionState,uint32_t) override{}
};
static void paired(ServerMailbox &m,Keyboard &k) {
    pending(m);assert(k.offerVerified(id,123456,0));assert(k.approveLocal(id,0));
    assert(m.approve(id));assert(m.readySent(id));
}
// Simulate foreground-only handoff; use actual canonical keyboard and gate.
static void drain(ServerMailbox &m,Keyboard &k) {
    const auto s=m.snapshot();
    if(s.phase!=ServerPhase::Active){k.transportFault(id);return;}
    if(k.state()!=SessionState::Active){m.cancel();return;}
    Record r{};
    if(m.pop(r)){
        uint8_t wire[WireSize]{};
        assert(encode(r.event,wire,sizeof wire));
        if(k.receiveVerified(r.session,wire,sizeof wire,1)!=InputResult::Accepted)m.cancel();
    }
    if(m.snapshot().phase!=ServerPhase::Active)k.transportFault(id);
    k.tick(1);
}
int main(){
    {ServerMailbox m;pending(m);assert(!m.readySent(id));assert(!m.push(key(1)));
     Record r{};assert(!m.pop(r));assert(m.snapshot().phase==ServerPhase::Closing);}
    {ServerMailbox m;assert(m.request(1));m.cancel();uint32_t ip=0;assert(!m.claim(ip));
     assert(!m.request(1));m.workerClosed();assert(m.acknowledgeClosed());assert(m.request(1));}
    {ServerMailbox m;active(m);assert(!m.push(key(1,Kind::Text,'H',id+1)));}
    {ServerMailbox m;active(m);Record bad{};bad.session=id;bad.kind=RecordKind::Ready;
     Record b[]={key(1),bad};assert(!m.pushBatch(b,2));
     Record r{};assert(!m.pop(r));}
    {ServerMailbox m;active(m);for(unsigned i=1;i<=16;i++)assert(m.push(key(i)));
     assert(!m.push(key(17)));Record r{};assert(!m.pop(r));}
    {ServerMailbox m;active(m);assert(m.push(key(1)));Record end{};end.kind=RecordKind::End;end.session=id;
     assert(!m.push(end));Record r{};assert(!m.pop(r));}
    {ServerMailbox m;TestEditor e;Keyboard k(e);paired(m,k);
     Record b[]={key(1,Kind::Text,'H'),key(2,Kind::Text,'E'),key(3,Kind::Text,'L'),key(4,Kind::Text,'P'),key(5,Kind::Enter,0)};
     assert(m.pushBatch(b,5));for(int i=0;i<6;++i)drain(m,k);
     assert(e.submitted.size()==1&&e.submitted[0]=="HELP"&&e.hidden);
     m.cancel();drain(m,k);assert(!e.hidden&&e.draft.empty());}
    {ServerMailbox m;TestEditor e;Keyboard k(e);paired(m,k);
     assert(m.push(key(1)));drain(m,k);assert(e.draft=="H");
     assert(m.push(key(3,Kind::Enter,0)));drain(m,k);
     assert(e.submitted.empty()&&!e.hidden&&e.draft.empty());}
    {ServerMailbox m;TestEditor e;Keyboard k(e);paired(m,k);
     assert(m.push(key(1)));drain(m,k);
     assert(m.push(key(1)));assert(m.push(key(2,Kind::Enter,0)));
     drain(m,k);drain(m,k);assert(e.submitted.empty()&&!e.hidden);}
    {ServerMailbox m;TestEditor e;Keyboard k(e);paired(m,k);e.reject=true;
     assert(m.push(key(1)));assert(m.push(key(2,Kind::Enter,0)));
     drain(m,k);drain(m,k);assert(e.submitted.empty()&&!e.hidden);}
    {ServerMailbox m;TestEditor e;Keyboard k(e);paired(m,k);assert(m.push(key(1)));
     drain(m,k);assert(m.push(key(2,Kind::Enter,0)));m.cancel();k.localAction();
     drain(m,k);assert(e.submitted.empty()&&!e.hidden&&e.draft.empty());}
    // A2 navigation shares the authenticated session and consumes no input.
    {ServerMailbox m;active(m);
     Record nav{};nav.kind=RecordKind::Nav;nav.session=id;nav.nav=NavAction::FocusNext;
     assert(m.push(nav));
     Record got{};assert(m.pop(got)&&got.kind==RecordKind::Nav&&got.nav==NavAction::FocusNext);
     assert(!m.pop(got));
     Record stray=nav;stray.session=id+1;assert(!m.push(stray));
     assert(m.snapshot().phase==ServerPhase::Closing);}
    // A nav value outside the closed set never reaches the foreground.
    {ServerMailbox m;active(m);
     Record nav{};nav.kind=RecordKind::Nav;nav.session=id;nav.nav=static_cast<NavAction>(0);
     assert(!m.push(nav));assert(m.snapshot().phase==ServerPhase::Closing);}
    // ADV cannot inject a display row; only the P4 may publish one.
    {ServerMailbox m;active(m);
     Record row{};row.kind=RecordKind::Display;row.session=id;
     row.display.op=DisplayOp::Line;row.display.length=2;
     memcpy(row.display.text,"HI",2);
     assert(!m.push(row));assert(m.snapshot().phase==ServerPhase::Closing);}
    // Mirror egress is subordinate to keyboard traffic: the worker only drains
    // display rows when no input is queued, so queued() must be exact.
    {ServerMailbox m;active(m);
     assert(m.queued()==0);
     assert(m.push(key(1)));assert(m.queued()==1);
     Record got{};assert(m.pop(got));assert(m.queued()==0);
     m.cancel();assert(m.queued()==0);}
    // P4 mirror rows are bounded, drop oldest, and are invalidated on close.
    {ServerMailbox m;active(m);
     for(unsigned i=0;i<10;++i){
      Record row{};row.kind=RecordKind::Display;row.session=id;
      row.display.op=DisplayOp::Line;row.display.row=uint8_t(i%MirrorRows);
      row.display.length=1;row.display.text[0]=char('A'+i);
      assert(m.pushDisplay(row));
     }
     unsigned seen=0;Record got{};
     while(m.popDisplay(got)){assert(got.kind==RecordKind::Display&&got.session==id);++seen;}
     assert(seen==8);
     Record bad{};bad.kind=RecordKind::Display;bad.session=id;
     bad.display.op=DisplayOp::Line;bad.display.row=MirrorRows;
     assert(!m.pushDisplay(bad));
     Record stale{};stale.kind=RecordKind::Display;stale.session=id+1;
     stale.display.op=DisplayOp::Line;stale.display.length=1;stale.display.text[0]='X';
     assert(!m.pushDisplay(stale));
     Record ok{};ok.kind=RecordKind::Display;ok.session=id;
     ok.display.op=DisplayOp::Line;ok.display.length=1;ok.display.text[0]='Z';
     assert(m.pushDisplay(ok));m.cancel();
     assert(!m.popDisplay(got));}
    puts("PASS: 17 mailbox, navigation and mirror integration scenarios");
}
