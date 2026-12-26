# Recovery PR: restore `src/main.cpp` only

**Status:** `main` tip `9518613` still has truncated `src/main.cpp` (24 bytes).

## Keep from PR #10 (already on main — do not revert)

- `src/NhShell.h`
- `src/NhShell.cpp`
- `docs/NH-HOME-SHELL.md`

## Restore this file only

| Check | Expected |
| --- | --- |
| Git blob SHA-1 | `023254baceade980aa64f45ce17169c0ee021bbb` |
| Byte size | `25082` |
| SHA-256 | `9a08f07b05aaccade00e48445fe0216f51f188c2e9a431e3d162a14387773dad` |
| Content | `wEXP-32 R01.6.7` |

### Commands (full checkout — GH Co-Pilot)

```sh
git fetch origin
git checkout -b janus/recovery-main-cpp-only origin/main
git cat-file -p 023254baceade980aa64f45ce17169c0ee021bbb > src/main.cpp
test "$(wc -c < src/main.cpp)" -eq 25082
test "$(git hash-object src/main.cpp)" = "023254baceade980aa64f45ce17169c0ee021bbb"
test "$(sha256sum src/main.cpp | awk '{print $1}')" = "9a08f07b05aaccade00e48445fe0216f51f188c2e9a431e3d162a14387773dad"
grep -q 'R01.6.7' src/main.cpp
pio run -e jc4880p4
git add src/main.cpp
git commit -m "fix: restore R01.6.7 main.cpp (blob 023254ba; PR #10 regression)"
```

Open PR with **only** `src/main.cpp`. Quorum merge. No flash until build evidence is attached.

## Out of scope for this PR

- Home shell wiring (`NhShell` install in `setup`)
- Emergency `#error` stubs
- Reverting NhShell adds
