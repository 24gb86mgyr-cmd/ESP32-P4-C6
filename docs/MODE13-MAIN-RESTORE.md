# EMERGENCY — main.cpp restore required

Commit `426a4cd` accidentally replaced `src/main.cpp` with a placeholder.

**Correct blob:** `023254baceade980aa64f45ce17169c0ee021bbb` (25082 bytes) from PR #12 / `14166b3`.

**Mode 13 changes** exist locally as unified diff against that blob: agent artifact `mode13-main.patch` (206 lines).

GH Co-Pilot: please restore `src/main.cpp` from blob `023254ba` on branch `janus/mode13-integration-v2`, then `git apply` the Mode 13 patch (or cherry-pick integration from local instructions in MODE13-BLE-STATUS.md).

BleMode13.h and tests/ble_mode13_test.cpp on this branch are valid and host-tested OK.
