#pragma once

namespace NHUplink {

// Foreground arbitration decisions for the remote control surface. main.cpp
// applies these directly; they live here so the navigation lifecycle can be
// exercised on the host instead of only on target.
//
// Physical and USB input always win, and private setup entry always wins,
// because that is where sensitive configuration is entered. Merely being off
// the terminal view is NOT a local override: a remote view change releases the
// editor but keeps the authenticated control session, so treating the new view
// as a local action would cancel the session the navigation just authorized.
inline bool localOverride(bool serialPending, bool entryActive) {
    return serialPending || entryActive;
}

// Tracks an in-progress remote view change. While it is active the shell's
// layout callback must release the editor through the adapter's transition
// path instead of cancelling the session. The scope restores the flag even on
// an early return from the view switch.
struct RemoteTransition {
    bool active = false;

    struct Scope {
        RemoteTransition &owner;
        explicit Scope(RemoteTransition &target) : owner(target) {
            owner.active = true;
        }
        ~Scope() { owner.active = false; }
        Scope(const Scope &) = delete;
        Scope &operator=(const Scope &) = delete;
    };
};

}
