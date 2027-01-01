#pragma once
#include "LinkSession.h"
#include <cstring>

namespace NHUplink {
using NHLink::Event;
using NHLink::Kind;
using NHLink::SessionState;
using NHLink::InputResult;

// Foreground-only interface. The implementation must use the same editor
// and submit action as the native touch keyboard. No interpreter here.
class Editor {
public:
    virtual bool available() const = 0;  // terminal visible, not private input
    virtual bool snapshot(char *text, size_t cap, size_t &cursor) const = 0;
    virtual void edit(const Event &event) = 0;
    virtual void submit() = 0;
    virtual void beginRemote() = 0;
    virtual void endRemote(bool clearOwnedDraft) = 0;
    virtual void present(SessionState state, uint32_t comparison) = 0;
    virtual ~Editor() = default;
};

class Keyboard {
    using Gate = NHLink::InputSession<>;
    Gate gate_;
    Editor &editor_;
    char shadow_[Gate::MaxLine+1]{};
    size_t len_ = 0, cursor_ = 0;
    bool owns_ = false, forceClear_ = false, settling_ = false;
    uint32_t comparison_ = 0;
    SessionState presented_ = SessionState::Idle;

    void resetShadow() {
        memset(shadow_, 0, sizeof shadow_);
        len_ = cursor_ = 0;
    }
    bool matches() const {
        char actual[Gate::MaxLine+1]{};
        size_t cursor = 0;
        return editor_.snapshot(actual, sizeof actual, cursor) &&
               cursor == cursor_ && !strncmp(actual, shadow_, sizeof actual);
    }
    void settle() {
        if (settling_) return;
        settling_ = true;
        if (gate_.state() == SessionState::Cleanup) {
            // Clear the known remote draft, or a failed remote editor
            // mutation. Preserve an unexpected draft that may now be local.
            const bool clear = owns_ && (forceClear_ || matches());
            owns_ = forceClear_ = false;
            resetShadow();
            editor_.endRemote(clear);
            gate_.acknowledgeCleanup();
        }
        if (presented_ != gate_.state()) {
            presented_ = gate_.state();
            editor_.present(presented_, comparison_);
        }
        settling_ = false;
    }
    // Release the editor while the authorized control session continues. Used
    // by a remote view change: the transport stays up, navigation stays
    // authorized, but no keystroke can reach a surface that is not the
    // terminal. Only the remotely owned draft is cleared.
    void detachRemote() {
        // Ownership boundary: queued input and the projected line belong to the
        // window that just closed and must not survive into the next one.
        gate_.discardInput();
        if (!owns_) return;
        const bool clear = matches();
        owns_ = false;
        resetShadow();
        editor_.endRemote(clear);
    }
    void fail(bool preserveUnexpectedDraft = false) {
        if (preserveUnexpectedDraft) owns_ = false;
        else forceClear_ = true;
        gate_.adapterFault(gate_.session());
        settle();
    }
    void project(const Event &e) {
        switch (e.kind) {
        case Kind::Text:
            // Gate already limits projected queued input to MaxLine.
            memmove(shadow_+cursor_+1, shadow_+cursor_, len_-cursor_+1);
            shadow_[cursor_++] = char(e.text);
            ++len_;
            break;
        case Kind::Backspace:
            if (cursor_) {
                memmove(shadow_+cursor_-1, shadow_+cursor_, len_-cursor_+1);
                --cursor_; --len_;
            }
            break;
        case Kind::Left: if (cursor_) --cursor_; break;
        case Kind::Right: if (cursor_ < len_) ++cursor_; break;
        case Kind::Escape: resetShadow(); break;
        default: break; // Enter invokes native submit separately.
        }
    }
public:
    explicit Keyboard(Editor &editor) : editor_(editor) {}
    SessionState state() const { return gate_.state(); }
    uint64_t session() const { return gate_.session(); }
    NHLink::EndReason reason() const { return gate_.reason(); }

    // Call only from foreground after the transport has verified an
    // encrypted peer connection AND matched a locally armed pairing window.
    // comparison is a six-digit channel-bound display value, NOT auth.
    bool offerVerified(uint64_t id, uint32_t comparison, uint32_t now) {
        gate_.poll(now); settle();
        if (gate_.state() != SessionState::Idle || comparison > 999999 ||
            !editor_.available()) return false;
        resetShadow();
        if (!matches() || !gate_.offer(id, now)) return false;
        comparison_ = comparison;
        settle();
        return true;
    }

    // Physical consent ONLY, for the current visible offer.
    bool approveLocal(uint64_t id, uint32_t now) {
        if (gate_.state() != SessionState::Pending || id != gate_.session())
            return false;
        resetShadow();
        if (!gate_.approve(id, editor_.available() && matches(), now)) {
            settle();
            return false;
        }
        owns_ = true;
        editor_.beginRemote();
        settle();
        return true;
    }

    InputResult receiveVerified(uint64_t id, const uint8_t *frame, size_t size,
                                uint32_t now) {
        // Text is legal only while this adapter owns an eligible terminal.
        // Available-but-unowned covers a view that is back on the terminal but
        // not yet reacquired, and a local draft that blocked reacquisition.
        if (!editor_.available() ||
            (gate_.state() == SessionState::Active && !owns_)) {
            detachRemote();
            fail(true);
            return InputResult::Ended;
        }
        auto result = gate_.receive(id, frame, size, now);
        settle();
        return result;
    }
    bool heartbeatVerified(uint64_t id, uint32_t now) {
        if (!editor_.available()) detachRemote();
        bool ok = gate_.heartbeat(id, now);
        settle();
        return ok;
    }
    void disconnect(uint64_t id) { gate_.disconnect(id); settle(); }
    void transportFault(uint64_t id) { gate_.adapterFault(id); settle(); }

    // Call before the touch/USB/Home action mutates the local editor. A local
    // action always wins and ends the remote session.
    void localAction() { gate_.localOverride(); settle(); }

    // A remote, authorized view change: give up the editor without ending the
    // authenticated session, so navigation can continue.
    void transition() { detachRemote(); settle(); }

    // Called after foreground physical input handling and transport fault
    // delivery. At most eight keystrokes per iteration.
    void tick(uint32_t now) {
        if (!editor_.available()) {
            // The terminal is not on screen. Drop the editor but keep the
            // authorized session, so navigation is not disconnected by a view
            // change; nothing is projected while detached.
            detachRemote();
            gate_.poll(now); settle();
            return;
        }
        if (!owns_ && gate_.state() == SessionState::Active) {
            // Back on an eligible terminal under the same authorization: take
            // the editor again, but only if the local draft is untouched.
            resetShadow();
            if (matches()) {
                editor_.beginRemote();
                owns_ = true;
            }
        }
        gate_.poll(now); settle();
        Event e{};
        for (unsigned budget=0; budget<8 && gate_.take(e, now); ++budget) {
            if (!editor_.available() || !matches()) {
                // Unexpected editor change may be a newly-owned local draft.
                fail(true);
                return;
            }
            if (e.kind == Kind::Enter) {
                // Native submit clears the remote draft before dispatch.
                // It may synchronously change views or enter private setup.
                // Drop ownership before calling it: never erase that new field.
                owns_ = false;
                resetShadow();
                editor_.submit();
                if (gate_.state() != SessionState::Active) { settle(); return; }
                if (!editor_.available() || !matches()) { fail(true); return; }
                owns_ = true;
            } else {
                project(e);
                editor_.edit(e);
                if (!matches()) { fail(); return; }
            }
        }
        settle();
    }
};
}
