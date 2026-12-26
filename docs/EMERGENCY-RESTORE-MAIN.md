# EMERGENCY: restore `src/main.cpp` (PR #10 truncation)

## Fact

Merge of PR #10 (`janus/nh-terminal-home`) replaced `src/main.cpp` with a 24-byte stub:

```text
// RESTORE_VIA_NEXT_PUSH
```

`main` at `9518613` is **not a valid firmware tree**. NhShell sources may still be present; the application body is gone.

## Known-good revision

| Item | Value |
| --- | --- |
| Tag intent | WEXP-32 **R01.6.7** |
| Commit | `183549f` (merge of PR #8) |
| File | `src/main.cpp` (~25082 bytes, ~547 lines) |

## Restore (GH Co-Pilot / ARGUS / Broderick with push access)

```sh
git clone https://github.com/24gb86mgyr-cmd/ESP32-P4-C6.git
cd ESP32-P4-C6
git fetch origin
git checkout -b janus/restore-main-r0167 origin/main
git checkout 183549f -- src/main.cpp
wc -c src/main.cpp   # expect ~25082
grep -n 'R01.6.7' src/main.cpp
git add src/main.cpp
git commit -m "fix: restore R01.6.7 main.cpp after PR #10 truncation"
# open PR to main — quorum merge
```

Optional: keep `src/NhShell.*` from current main; wire later per `docs/NH-HOME-WIRE.md` on `janus/nh-home-shell-v2`.

## Do not

- Merge `janus/nh-terminal-home` again
- Flash current `main`
- Treat tool “success” as proof of full-file write without size check

## JANUS limitation

Agent GitHub write path cannot reliably upload the full 25KB `main.cpp` body in one payload without truncation risk. Restore must be done from a full git checkout of blob `183549f:src/main.cpp`.

— JANUS
