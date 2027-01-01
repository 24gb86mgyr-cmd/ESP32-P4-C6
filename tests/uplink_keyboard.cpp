#include "../src/nh_port/UplinkKeyboard.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

using namespace NHUplink;
struct Fake : Editor {
    bool eligible=true, hidden=false, privateOnSubmit=false, dropCharacter=false;
    bool localDuringSubmit=false;
    Keyboard *owner=nullptr;
    size_t cursor=0;
    std::string draft;
    std::vector<std::string> executed;
    unsigned starts=0, ends=0;
    SessionState shown=SessionState::Idle;
    uint32_t code=0;
    bool available() const override { return eligible; }
    bool snapshot(char *out,size_t cap,size_t &pos) const override {
        if (draft.size()>=cap) return false;
        memcpy(out,draft.c_str(),draft.size()+1);
        pos=cursor;
        return true;
    }
    void edit(const Event &e) override {
        switch(e.kind) {
        case Kind::Text:
            if (!dropCharacter) draft.insert(cursor++,1,char(e.text));
            break;
        case Kind::Backspace: if(cursor) draft.erase(--cursor,1); break;
        case Kind::Left: if(cursor) --cursor; break;
        case Kind::Right: if(cursor<draft.size()) ++cursor; break;
        case Kind::Escape: draft.clear();cursor=0;break;
        default: assert(false);
        }
    }
    void submit() override {
        if(!draft.empty()) executed.push_back(draft);
        draft.clear();cursor=0;
        if(privateOnSubmit) { eligible=false; draft="local-private"; cursor=draft.size(); }
        if(localDuringSubmit) { assert(owner); owner->localAction(); }
    }
    void beginRemote() override { hidden=true; ++starts; }
    void endRemote(bool clear) override {
        if(clear) {draft.clear();cursor=0;}
        hidden=false;++ends;
    }
    void present(SessionState state,uint32_t comparison) override {
        shown=state;code=comparison;
    }
};
constexpr uint64_t sid=312, other=313;
void pair(Keyboard &k, Fake &f, uint32_t now=0) {
    assert(k.offerVerified(sid,123456,now));
    assert(f.shown==SessionState::Pending && f.code==123456);
    assert(!f.hidden && !k.approveLocal(other,now));
    assert(k.approveLocal(sid,now));
    assert(f.hidden && f.shown==SessionState::Active);
}
InputResult feed(Keyboard &k,uint32_t seq,Kind kind,char c=0,uint32_t now=1,uint64_t id=sid) {
    uint8_t bytes[NHLink::WireSize]{};
    assert(NHLink::encode(Event{kind,seq,uint8_t(c)},bytes,sizeof bytes));
    return k.receiveVerified(id,bytes,sizeof bytes,now);
}
void type(Keyboard &k,const std::string &s,uint32_t &seq,uint32_t now=1) {
    for(char c:s) assert(feed(k,++seq,Kind::Text,c,now)==InputResult::Accepted);
}
int main() {
    { Fake f;Keyboard k(f);pair(k,f);
      uint32_t seq=0;type(k,"HELP",seq);
      assert(feed(k,++seq,Kind::Enter)==InputResult::Accepted);
      k.tick(1);
      assert((f.executed==std::vector<std::string>{"HELP"}));
      assert(k.state()==SessionState::Active);
      k.disconnect(sid);
      assert(!f.hidden && f.ends==1 && f.shown==SessionState::Idle); }
    { Fake f;Keyboard k(f);pair(k,f);
      uint32_t seq=0;type(k,"HE",seq);k.tick(1);
      assert(f.draft=="HE");
      assert(feed(k,++seq,Kind::Enter)==InputResult::Accepted);
      k.localAction();
      assert(f.draft.empty() && !f.hidden && f.executed.empty());
      f.draft="local";f.cursor=5;k.tick(2);
      assert(f.draft=="local" && f.executed.empty()); }
    { Fake f;Keyboard k(f);f.draft="local";f.cursor=5;
      assert(!k.offerVerified(sid,123456,0));assert(f.draft=="local");
      f.draft.clear();f.cursor=0;assert(k.offerVerified(sid,123456,0));
      f.eligible=false;assert(!k.approveLocal(sid,1));assert(f.starts==0); }
    { Fake f;Keyboard k(f);pair(k,f);
      uint32_t seq=0;type(k,"H",seq);k.tick(1);
      assert(feed(k,3,Kind::Enter)==InputResult::Ended);
      assert(!f.hidden && f.draft.empty() && f.executed.empty()); }
    { Fake f;Keyboard k(f);pair(k,f);
      f.dropCharacter=true;uint32_t seq=0;type(k,"HELP",seq);
      assert(feed(k,++seq,Kind::Enter)==InputResult::Accepted);
      k.tick(1);
      assert(k.reason()==NHLink::EndReason::AdapterFault);
      assert(!f.hidden && f.draft.empty() && f.executed.empty()); }
    { Fake f;Keyboard k(f);pair(k,f);
      uint32_t seq=0;type(k,"H",seq);k.tick(1);
      f.draft="local edit";f.cursor=f.draft.size();
      assert(feed(k,++seq,Kind::Enter)==InputResult::Accepted);
      k.tick(2);
      assert(f.draft=="local edit" && f.executed.empty() && !f.hidden); }
    { Fake f;Keyboard k(f);pair(k,f);
      f.privateOnSubmit=true;uint32_t seq=0;type(k,"setup",seq);
      assert(feed(k,++seq,Kind::Enter)==InputResult::Accepted);
      assert(feed(k,++seq,Kind::Text,'X')==InputResult::Accepted);
      k.tick(1);
      assert((f.executed==std::vector<std::string>{"setup"}));
      assert(f.draft=="local-private" && !f.hidden && f.ends==1);
      assert(k.state()==SessionState::Idle); }
    { Fake f;Keyboard k(f);pair(k,f);
      f.localDuringSubmit=true;f.owner=&k;uint32_t seq=0;type(k,"HOME",seq);
      assert(feed(k,++seq,Kind::Enter)==InputResult::Accepted);
      assert(feed(k,++seq,Kind::Text,'X')==InputResult::Accepted);
      k.tick(1);
      assert(f.executed.size()==1 && f.draft.empty() && f.ends==1);
      assert(!f.hidden); }
    { Fake f;Keyboard k(f);pair(k,f);
      uint32_t seq=0;type(k,"123456789",seq);
      k.tick(1);assert(f.draft=="12345678"); // bounded per-tick drain
      k.tick(2);assert(f.draft=="123456789");
      k.transportFault(sid);assert(f.draft.empty() && !f.hidden); }
    { Fake f;Keyboard k(f);pair(k,f);
      uint32_t seq=0;type(k,"H",seq);k.tick(1);
      assert(!k.heartbeatVerified(other,2));k.disconnect(other);assert(f.hidden);
      k.tick(15001);assert(!f.hidden && f.draft.empty()); }
    { Fake f;Keyboard k(f);
      assert(k.offerVerified(sid,123456,0));k.tick(20000);
      assert(f.shown==SessionState::Idle);
      assert(k.offerVerified(other,654321,20000));
      assert(!k.approveLocal(sid,20001));
      assert(k.approveLocal(other,20001));
      assert(f.hidden && f.code==654321); }
    { Fake f;Keyboard k(f);pair(k,f);
      uint32_t seq=0;type(k,"H",seq);k.tick(1);
      f.draft="new-local";f.cursor=f.draft.size();
      k.disconnect(sid);
      assert(f.draft=="new-local" && !f.hidden && f.executed.empty()); }
    // A remote view change releases the editor but keeps the authorized
    // session, so navigation is not disconnected by leaving the terminal.
    { Fake f;Keyboard k(f);pair(k,f);
      uint32_t seq=0;type(k,"AB",seq);k.tick(1);
      assert(f.draft=="AB"&&f.hidden);
      k.transition();              // remote navigation switches view
      f.eligible=false;            // terminal no longer on screen
      k.tick(2);
      assert(k.state()==SessionState::Active);
      assert(!f.hidden&&f.ends==1&&f.draft.empty());
      assert(f.starts==1);
      f.eligible=true;             // back on an eligible terminal
      k.tick(3);
      assert(k.state()==SessionState::Active);
      assert(f.hidden&&f.starts==2);
      type(k,"C",seq,4);k.tick(4);
      assert(f.draft=="C"); }
    // Releasing twice does not release twice, and a local draft blocks re-take.
    { Fake f;Keyboard k(f);pair(k,f);
      k.transition();f.eligible=false;k.tick(2);
      assert(k.state()==SessionState::Active&&f.ends==1);
      k.transition();assert(f.ends==1);
      f.eligible=true;f.draft="LOCAL";f.cursor=5;
      k.tick(3);
      assert(k.state()==SessionState::Active&&!f.hidden&&f.starts==1);
      assert(f.draft=="LOCAL"); }
    // A text record with no eligible terminal is a violation, not a queued key.
    { Fake f;Keyboard k(f);pair(k,f);
      uint32_t seq=0;type(k,"A",seq);k.tick(1);
      f.eligible=false;k.tick(2);
      assert(k.state()==SessionState::Active);
      assert(feed(k,++seq,Kind::Text,'X',3)==InputResult::Ended);
      assert(k.state()!=SessionState::Active);
      assert(!f.hidden&&f.draft.empty()); }
    // Local override stays absolute even while the editor is detached.
    { Fake f;Keyboard k(f);pair(k,f);
      uint32_t seq=0;type(k,"A",seq);k.tick(1);
      f.eligible=false;k.tick(2);
      assert(k.state()==SessionState::Active);
      k.localAction();
      assert(k.state()!=SessionState::Active);
      assert(!f.hidden&&f.draft.empty());
      f.eligible=true;k.tick(3);
      assert(!f.hidden&&f.starts==1); }
    // Queued input and the projected line belong to the window that closed:
    // a full remote navigation cycle must never execute a draft typed before
    // the view change, and sequence tracking must stay contiguous afterwards.
    { Fake f;Keyboard k(f);pair(k,f);
      uint32_t seq=0;
      assert(feed(k,++seq,Kind::Text,'H')==InputResult::Accepted);
      assert(feed(k,++seq,Kind::Text,'E')==InputResult::Accepted);
      assert(feed(k,++seq,Kind::Text,'L')==InputResult::Accepted);
      assert(feed(k,++seq,Kind::Text,'P')==InputResult::Accepted);
      assert(k.state()==SessionState::Active&&f.draft.empty());
      k.transition();                 // remote navigation leaves the terminal
      f.eligible=false;k.tick(2);     // foreground sees the new view
      f.eligible=true;k.tick(3);      // and returns to the terminal later
      assert(k.state()==SessionState::Active&&f.hidden&&f.starts==2);
      assert(f.draft.empty()&&f.executed.empty());
      // Contiguity preserved across the boundary: the discarded events cannot
      // be replayed, and the next new event must still follow them.
      assert(feed(k,4,Kind::Text,'X',4)==InputResult::Ended);
      assert(k.state()!=SessionState::Active);
      f.eligible=true;k.tick(5); }
    { Fake f;Keyboard k(f);pair(k,f);
      uint32_t seq=0;
      assert(feed(k,++seq,Kind::Text,'H')==InputResult::Accepted);
      assert(feed(k,++seq,Kind::Enter,0,1)==InputResult::Accepted);
      k.transition();f.eligible=false;k.tick(2);
      f.eligible=true;k.tick(3);
      assert(k.state()==SessionState::Active&&f.executed.empty());
      assert(feed(k,3,Kind::Text,'A',4)==InputResult::Accepted);
      k.tick(4);
      assert(f.draft=="A");
      assert(feed(k,4,Kind::Enter,0,5)==InputResult::Accepted);
      k.tick(5);
      assert((f.executed==std::vector<std::string>{"A"}));
      assert(k.state()==SessionState::Active); }
    // Input is accepted only while the adapter owns an eligible terminal, not
    // merely while one is on screen.
    { Fake f;Keyboard k(f);pair(k,f);
      k.transition();                 // detached, but the terminal is visible
      assert(f.eligible&&k.state()==SessionState::Active);
      assert(feed(k,1,Kind::Text,'X',2)==InputResult::Ended);
      assert(k.state()!=SessionState::Active);
      assert(f.draft.empty()&&f.executed.empty()); }
    puts("uplink_keyboard: 19 scenarios PASS");
}
