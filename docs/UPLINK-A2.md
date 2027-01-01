# UPLINK P4 A2 — navigation and bounded output mirroring

This document describes the A2 extension of the authenticated ADV-to-P4 uplink
that A1 established. It covers the wire format change, the two new record
types, the P4-side handling, and how the change is rolled back.

A1 transport, pairing and authentication behaviour is unchanged: the same TLS
1.2 PSK endpoint on port 7443, the same mailbox governance, the same physical
authorization requirement, and the same foreground-only pump.

## Wire version break

`NHLink` records are still 64 bytes with the `N`,`H` magic, but the version
byte is now `2`.

| byte | meaning |
| --- | --- |
| 0 | magic `N` |
| 1 | magic `H` |
| 2 | wire version (2) |
| 3 | record kind |
| 4..11 | session identifier (little endian) |
| 12..63 | kind-specific payload, all unused trailing bytes zero |

Record kinds: `Offer=1`, `Ready=2`, `Input=3`, `Heartbeat=4`, `End=5`,
`Nav=6`, `Display=7`.

Version 1 records are rejected by both endpoints. This is a coordinated
upgrade: the ADV and the P4 must be flashed with the matching pair, because a
v1 receiver cannot decode a v2 record and vice versa. There is no
downgrade path and no negotiation, by design — a silent partial upgrade would
reintroduce the ambiguity the version byte exists to prevent.

## Navigation (`Nav=6`, ADV to P4 only)

Payload byte 12 carries `NavAction`:

| value | action | effect on the P4 |
| --- | --- | --- |
| 1 | `FocusPrev` | move home-card focus back one card, wrapping |
| 2 | `FocusNext` | move home-card focus forward one card, wrapping |
| 3 | `Open` | open the focused card (terminal if the focus has no panel) |
| 4 | `Home` | return to the module home shell |
| 5 | `Terminal` | open the terminal view |
| 6 | `MirrorOn` | accept mirror rows for this session |
| 7 | `MirrorOff` | stop and clear mirror rows |

`NavCount` is 7; any other value fails validation and terminates the session
rather than being ignored.

The P4 accepts a `Nav` record only when the mailbox is `Active`, the record
session matches the active session, and the canonical keyboard session is
`Active`. Anything else is a protocol fault and closes the session.

Navigation reuses the existing surfaces. `FocusPrev`/`FocusNext` update the
same focus index the encoder and touch paths drive, and the resulting highlight
is reported back through mirror row 0 so the ADV operator sees the change
without any new LVGL style, widget, or animation. `Open`, `Home` and `Terminal`
call the same shell entry points the local UI calls.

## View changes release the editor, not the session

`Open`, `Home` and `Terminal` change the active view. The input contract still
gives keyboard ownership to exactly one surface, so a view change releases the
terminal editor — otherwise a remote session would keep typing into a widget
that no longer exists. What changes is scope: the release is of terminal editor
ownership only. The authenticated control session continues, the transport stays
up, and the ADV can keep navigating without reconnecting or re-authorizing.

The adapter implements this with `Keyboard::detachRemote()`: it discards queued
input and the projected line for the window that just closed, clears only the
remotely owned draft, drops the editor, and leaves the session gate untouched.
Sequence tracking survives the boundary, so a discarded keystroke can never be
replayed into the next window — a draft typed before a view change is dropped,
not executed on return.
When an eligible terminal is on screen again the adapter reacquires ownership
itself (`beginRemote`), but only if the local draft is untouched; a local draft
always wins. Local override stays absolute — a local action on the P4 ends the
session regardless of editor state.

Remote text is restricted to eligible terminal surfaces, and ownership is
checked at delivery rather than at the next tick: a text record that arrives
while the editor is detached — or while a terminal is on screen but not yet
reacquired — is a protocol fault, not a silent drop. The session ends, nothing
is typed, and the ADV must pair again. Being off the terminal view is not a
local action, so the foreground loop does not cancel the session on that basis
alone; physical input and sensitive setup entry still do. Sensitive
configuration remains local-only, so it is never an eligible text surface.

A view change caused locally is unchanged: it releases the editor, and because
`uplinkLocalAction()` also cancels the session, remote authority ends as before.

## Mirror egress is subordinate to keyboard traffic

Mirror rows are drained by the transport worker at most four per read cycle and
only while no inbound input record is waiting, so a mirror burst can never delay
a keystroke or a navigation event. Rows are best-effort: the outbox drops the
oldest row when full and is cleared at every session boundary.

## Output mirroring (`Display=7`, P4 to ADV only)

A `Display` record carries a single mirror row:

| byte | meaning |
| --- | --- |
| 12 | `DisplayOp`: `Clear=1` or `Line=2` |
| 13 | row index, 0 to `MirrorRows-1` (5 rows) |
| 14 | text length, 0 to `MirrorText` (38) |
| 15.. | text bytes |

A `Line` with length 0 is valid and blanks that row. Text is printable ASCII;
anything else is replaced with `?` by the producer. Rows are top-aligned, so a
short terminal tail occupies the first rows rather than the last.

Consent is explicit and per session. `MirrorOn` authorizes mirroring for the
current session only, starting from a cleared mirror: the P4 sends a `Clear`
record followed by a full snapshot of all rows, so no row from an earlier
session can survive. A fault, disconnect, cancellation or different session
identifier drops consent, content and pending rows together. Without a fresh
`MirrorOn` the P4 publishes nothing at all for the new session, which the host
tests assert by driving a session A that mirrored and then a session B whose
first opt-in has not happened.

The P4 publishes at most four rows per transport read cycle from an 8-entry
outbox. Rows are only produced for a session that is `Active` with a matching
session identifier, only when the ADV asked for mirroring in that session, and
only for rows whose content changed. When the outbox is full the oldest row is
dropped: a mirror is a best-effort view of a terminal that is still
authoritative on the P4, so staleness is preferred over backpressure that would
stall input. The full snapshot sent on opt-in means a dropped row is always
recoverable from the rows that follow.

Row 0 is the focus status line (`MODULE NN <CARD>`). Rows 1 to 4 are the tail
of the terminal buffer. The mirror is bounded at 5 rows by 38 columns; it never
grows with terminal history, and it carries no scrollback.

`Display` records are rejected if they arrive from the ADV direction, carry a
stale session, or name a row outside the bounded range. Nothing about the
mirror is persisted; closing the session clears the outbox, and the next
session must opt in again.

The terminal itself remains authoritative on the P4. Mirroring is optional,
never required for keyboard function, and adds no dependency on the ADV: with
no ADV connected the P4 behaves exactly as before.

## Independent operation

Both devices stay independently usable. The P4 never blocks on the uplink —
the pump is foreground and bounded — and the ADV keeps its local keyboard,
deck and terminal behaviour whether or not a P4 is paired. No backend or cloud
service is involved at any point; pairing is direct over the local network.

## Rollback

The A2 change is a matched pair. To roll back, restore both endpoints to the
A1 pair together:

1. ADV: revert `firmware/shared/LinkWire.h` and the R03.0 A2 files to the A1
   state (the commit preceding this change on the branch).
2. P4: revert `src/nh_port/LinkWire.h` and the A2 changes to the same effect.

Because the version byte differs, a mismatched pair fails closed: the receiver
rejects the record and the session closes. It does not misinterpret records.
Rolling back one side only therefore degrades to "pairing succeeds, transport
refuses records", which is safe but non-functional, so both sides are reverted
together.

## Evidence

Host-native regression suites cover the wire codec, navigation effects, mirror
boundedness and sanitization, mailbox outbox behaviour, and the ADV client
session state machine. Target builds require the PlatformIO toolchain, which is
not available in this environment; no target build or flash was performed and
no result here should be read as a hardware qualification.
