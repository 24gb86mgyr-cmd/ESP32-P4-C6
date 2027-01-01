# Control session and keyboard ownership — implemented contract

Status: implemented in A2. `src/nh_port/UplinkKeyboard.h` separates authenticated
session continuity from terminal editor ownership, and `src/main.cpp` routes
remote view changes through that path. The invariants below are the ones the
code now enforces; `tests/uplink_keyboard.cpp` exercises each of them. Physical
authorization, local override and every existing gate are unchanged.

## Problem

A2 navigation can move focus, but `Open`, `Home` and `Terminal` change the P4
view. The current input contract gives keyboard ownership to exactly one
surface, so a view change must release it and the session ends. That is safe but
it means one authorized session cannot drive a sequence of navigation steps that
cross a view change.

Two different authorities are being conflated:

- the authenticated session, which proves which paired ADV may control the P4;
- terminal editor ownership, which decides which surface may accept keystrokes.

## Proposed separation

An authenticated control session and terminal keyboard ownership become
independent, with these invariants.

1. A control session is established only by the existing pairing flow, and only
   after physical authorization on the P4. No new path to authorization is
   introduced.
2. An authorized control session may issue bounded navigation on permitted
   surfaces. Navigation is limited to the actions A2 already defines; it cannot
   type text, submit, or reach a control that is not a permitted navigation
   target.
3. Keystrokes are accepted only by an eligible terminal editor. A control
   session that is not currently holding terminal ownership can navigate but
   cannot send text, and a rejected text event is a protocol fault, not a
   silent drop.
4. A view change moves control-session ownership of navigation without granting
   text authority. Terminal ownership is released and must be reacquired.
5. Terminal ownership is reacquired only through an explicit approved state
   transition — an operator action on the P4 or an explicit remote request that
   the P4 accepts under its own policy. It never happens implicitly as a side
   effect of navigation.
6. On release, only the remotely owned editor draft is cleared. Local drafts,
   scrollback, command history and unrelated state are untouched.
7. Text is never sent to setup surfaces or credential entry. Those surfaces are
   excluded by kind, not by name matching, so a future surface cannot be
   accidentally included.

## Revocation

Remote authority — control session and any terminal ownership — is revoked, and
fresh pairing is required, when:

- the operator acts locally (physical local override always wins);
- a transport fault, timeout or protocol violation occurs;
- the device reboots;
- a local-only sensitive surface is entered, including credential or setup
  entry.

Revocation is not a pause. A revoked session cannot be resumed by retry; it is
replaced by a new pairing with fresh physical authorization.

## What this contract does not change

- Physical authorization stays mandatory for every session.
- The mirror remains optional, per session, and bounded as A2 defines it.
- Local operation of both devices stays independent of the uplink.
- No backend or cloud dependency is introduced.

## Implementation

- `Keyboard::transition()` performs a remote view change: `detachRemote()` then
  `settle()`. The session gate is untouched, so the authenticated session
  survives while the editor is released.
- `detachRemote()` is an ownership boundary: it calls `Gate::discardInput()`,
  which drops queued input and the gate's projected line, then clears only the
  remotely owned draft (`endRemote(clear)` with `clear` true only when the
  shadow still matches) and resets the shadow. Sequence tracking is preserved by
  `discardInput()`: the next accepted event must still be contiguous with the
  last accepted one, so discarded input cannot be replayed or reordered into a
  later ownership window.
- `receiveVerified()` treats text without terminal ownership as a fault, and
  decides that immediately rather than at the next tick: text is refused when no
  eligible terminal is on screen, and also when a terminal is available but this
  adapter does not own it — a view that has returned to the terminal but is not
  yet reacquired, or a local draft that blocked reacquisition. The editor is
  detached, `fail(true)` ends the session, and `InputResult::Ended` is returned
  so the server revokes the transport session.
- `heartbeatVerified()` detaches rather than ending the session, so liveness
  traffic during navigation does not cost the session.
- `tick()` detaches when the editor is unavailable, then reacquires
  (`beginRemote`) only when the gate is active and the local draft is untouched.
  `matches()` is checked first, so a local draft always blocks reacquisition.
- `localAction()` is unchanged and still ends the session from any state,
  detached or attached.
- Foreground arbitration lives in `src/nh_port/UplinkForeground.h` and is used
  by `src/main.cpp`: physical/USB input and private setup entry are local
  overrides, while being off the terminal view is not. `RemoteTransition` scopes
  a remote view change so the shell's layout callback routes to
  `Keyboard::transition()` instead of cancelling the session.

## Questions resolved by ARGUS direction

1. Reacquisition after a permitted view change needs no new P4-local
   confirmation and no new remote request: the same authorized session
   reacquires when an eligible terminal returns. Physical authorization is still
   required to establish the session in the first place.
2. Permitted navigation targets are unchanged from A2: focus, `Open`, `Home`,
   `Terminal`, and mirror opt-in/opt-out. Navigation never carries text
   authority.
3. A session survives a view change with an uncommitted remote draft; that draft
   is discarded, because only the remotely owned draft is cleared and local
   drafts are never touched.
4. A text event without terminal ownership is a session fault, as implemented.
