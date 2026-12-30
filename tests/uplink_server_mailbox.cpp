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
    puts("PASS: 11 mailbox and canonical keyboard integration scenarios");
}
