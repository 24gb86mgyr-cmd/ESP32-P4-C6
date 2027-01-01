#include "../src/nh_port/UplinkForeground.h"
#include "../src/nh_port/UplinkKeyboard.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace NHUplink;

// Minimal editor that models the terminal surface: it is available only while
// the terminal view is on screen, and it records what remote input did.
struct Fake : Editor {
    bool eligible = true, hidden = false;
    bool executedLocal = false;
    std::string draft;
    size_t cursor = 0;
    std::vector<std::string> executed;
    unsigned starts = 0, ends = 0;
    SessionState shown = SessionState::Idle;
    bool available() const override { return eligible; }
    bool snapshot(char *out, size_t cap, size_t &pos) const override {
        if (draft.size() >= cap) return false;
        memcpy(out, draft.c_str(), draft.size() + 1);
        pos = cursor;
        return true;
    }
    void edit(const Event &e) override {
        if (e.kind == Kind::Text) draft.insert(cursor++, 1, char(e.text));
        else if (e.kind == Kind::Backspace && cursor) draft.erase(--cursor, 1);
    }
    void submit() override {
        if (!draft.empty()) executed.push_back(draft);
        draft.clear();
        cursor = 0;
    }
    void beginRemote() override { hidden = true; ++starts; }
    void endRemote(bool clear) override {
        if (clear) { draft.clear(); cursor = 0; }
        hidden = false;
        ++ends;
    }
    void present(SessionState state, uint32_t) override { shown = state; }
};

static constexpr uint64_t sid = 900;

static void pair(Keyboard &k, Fake &f) {
    assert(k.offerVerified(sid, 123456, 0));
    assert(k.approveLocal(sid, 0));
    assert(k.state() == SessionState::Active && f.hidden);
}

static InputResult text(Keyboard &k, uint32_t seq, char c, uint32_t now = 1) {
    uint8_t bytes[NHLink::WireSize]{};
    assert(NHLink::encode(Event{Kind::Text, seq, uint8_t(c)}, bytes, sizeof bytes));
    return k.receiveVerified(sid, bytes, sizeof bytes, now);
}

int main() {
    // Loop arbitration: only physical/USB input and private setup entry are
    // local overrides. A remote view change leaves the terminal view without
    // being a local action, which is what kept cancelling the session.
    {
        assert(!NHUplink::localOverride(false, false));
        assert(NHUplink::localOverride(true, false));
        assert(NHUplink::localOverride(false, true));
        assert(NHUplink::localOverride(true, true));
        // Explicitly: sitting off the terminal with no physical input must not
        // cancel. Treating that as a local action defeated remote navigation.
        assert(!NHUplink::localOverride(false, false));
    }
    // Transition scope: active only for the view switch, and the shell's layout
    // callback routes to the adapter's transition while it is active.
    {
        NHUplink::RemoteTransition transition;
        assert(!transition.active);
        {
            const NHUplink::RemoteTransition::Scope scope(transition);
            assert(transition.active);
        }
        assert(!transition.active);
    }
    // Foreground navigation lifecycle, in the order main.cpp runs it: remote
    // navigation arrives, the view switch calls the layout callback, the loop
    // sees a non-terminal view, and the session must still be alive with no
    // queued draft carried across the boundary.
    {
        Fake f;
        Keyboard k(f);
        pair(k, f);
        NHUplink::RemoteTransition transition;
        uint32_t seq = 0;
        assert(text(k, ++seq, 'H') == InputResult::Accepted);
        assert(text(k, ++seq, 'I') == InputResult::Accepted);
        // Remote Open: apply navigation, then switch the view under the scope.
        {
            const NHUplink::RemoteTransition::Scope scope(transition);
            assert(transition.active);
            k.transition();            // layout callback path, not cancel
            f.eligible = false;        // the new view is not a terminal
        }
        assert(!transition.active);
        // Loop iteration: off-terminal, no physical input, so no local action.
        assert(!NHUplink::localOverride(false, false));
        k.tick(2);
        assert(k.state() == SessionState::Active);
        assert(f.draft.empty() && f.executed.empty() && !f.hidden);
        // A navigation action while detached is still authorized.
        assert(k.state() == SessionState::Active);
        // Return to the terminal: reacquired, empty, nothing replayed.
        f.eligible = true;
        k.tick(3);
        assert(k.state() == SessionState::Active && f.hidden && f.starts == 2);
        assert(f.draft.empty() && f.executed.empty());
        assert(text(k, ++seq, 'O', 4) == InputResult::Accepted);
        k.tick(4);
        assert(f.draft == "O");
        // A genuinely local action still ends the session absolutely.
        k.localAction();
        assert(k.state() != SessionState::Active);
        f.eligible = true;
        k.tick(5);
        assert(!f.hidden);
    }
    // Sensitive setup entry remains local-only: it is a local override even
    // with no serial traffic, so remote control cannot reach it.
    {
        Fake f;
        Keyboard k(f);
        pair(k, f);
        assert(NHUplink::localOverride(false, true));
        k.localAction();               // what the loop does for entry != None
        assert(k.state() != SessionState::Active);
    }
    std::puts("PASS foreground navigation lifecycle: arbitration, transition scope, queued input reset, local override");
    return 0;
}
