# Control session and keyboard ownership — proposed contract

Status: proposal for independent review by JANUS. Not implemented. A2 keeps the
existing fail-closed behaviour, where a view change releases remote keyboard
ownership and closes the transport. Nothing in this document is wired into the
firmware, and no gate is bypassed to make navigation appear continuous.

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

## Questions for JANUS

1. Should reacquisition after a permitted view change require a P4-local
   confirmation, or is an explicit remote request accepted under the existing
   armed-session state sufficient?
2. Which surfaces are permitted navigation targets, and should the permitted set
   be a property of the surface or of the navigation action?
3. Should a control session survive a view change while an editor holds an
   uncommitted remote draft, or must the draft be committed or discarded first?
4. What is the correct failure mode when a text event arrives without terminal
   ownership: session fault as proposed, or a narrower renegotiation?
