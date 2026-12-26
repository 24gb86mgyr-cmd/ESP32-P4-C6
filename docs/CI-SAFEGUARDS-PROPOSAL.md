# CI safeguards proposal (draft)

This is a proposal, not an implemented workflow or an assertion that the
current firmware passes. It applies to PRs into `main` and leaves room to
refactor the implementation while retaining its documented behavior.

## Current evidence and prerequisites

- At `951861375455369c14493a15a97518317830822c`, `src/main.cpp` contains only
  `// RESTORE_VIA_NEXT_PUSH`. It supplies neither Arduino `setup()` nor
  `loop()`, and cannot provide the documented Home/terminal behavior. Restore
  the intended firmware in a separately reviewed change before requiring a
  green target build; do not treat this proposal as the restoration.
- `platformio.ini` defines `jc4880p4`, using pioarduino 55.03.36-1, local
  GT911 and Guition libraries, and LVGL `~8.3.0`. The BSP documentation warns
  that this board needs the ESP32-P4 ES variant and this platform version.
  `default_16MB.csv` comes from the platform, not this repository.
- There is no checked-in Actions workflow, release manifest, or firmware
  binary. GitHub lists one dynamic Copilot workflow, not a firmware check.
  The published `v1.9-p4-R01.6.3` release currently has no assets.
- Main's branch endpoint reports `protected: false`; the rulesets and active
  branch-rules endpoints returned empty lists. Detailed branch protection and
  Actions permissions were inaccessible to this integration (403), so an
  administrator must confirm effective settings and available plan features.
- PlatformIO is not installed here and trusted dependency acquisition has not
  been established. No target build was run. A trusted runner with verified
  access to the platform archive, its transitive packages, LVGL, and a pinned
  PlatformIO Core is required; do not bypass TLS or use unverified downloads.

## Checks to implement in a separate PR

Use the following stable, unique job/check names. Run every required job for
every PR to `main` and for merge-queue candidates if enabled, without path
filters that leave required checks pending or let deletions skip validation.
Fail on missing inputs, dependency-fetch failures, test failures or missing
artifacts; do not turn these into successful skips.

| Required status | Proposed acceptance criteria |
| --- | --- |
| `ci / firmware-jc4880p4` | On a clean runner, build and link with `pio run -e jc4880p4` without `include/WexpWifiProfile.h` or device credentials. Require the resulting `.pio/build/jc4880p4/firmware.elf` and `firmware.bin`; never upload or flash. Compile/link errors, including missing Arduino entrypoints, fail the job. |
| `ci / entrypoint-integrity` | Check the linked target ELF using the matching toolchain's symbol tools for defined Arduino `setup()` and `loop()` entrypoints, in addition to the actual build. Add host-testable startup/dispatch behavior tests as the restored code permits: boot selects Home, Terminal opens, Home returns, and the terminal dispatcher remains usable. Keep Arduino wrappers if internals move; intentional behavior changes require updated tests and review. A symbol check alone does not establish runtime behavior. |
| `ci / host-regressions` | Run `python3 tools/test_check_p4.py`; compile/run `tests/network_list.cpp` with `g++ -std=c++11 -Wall -Wextra -Werror`; compile/run `components/nh_status/status_adapter.cpp` with `tests/nh_status/status_adapter_test.cpp` and `-lcjson`, passing `tests/nh_status/fixtures` as its argument (see `components/nh_status/README.md`). Install the cJSON development package from a trusted source. Retain assertions and add behavior tests for restored firmware as seams become testable. |
| `ci / dependencies-and-release` | Parse the board and library JSON files; verify referenced local symlinks, board, framework, ES variant, flash/partition configuration and compatible manifest metadata. Validate pinned dependency versions and trusted checksums/provenance when introduced, including transitive downloads. Validate any release manifest against its actual files, tag, target and checksums; reject missing, extra or mismatched declared assets. With no release manifest or assets today, check the repository's existing metadata and report release-asset validation as not applicable, not as evidence of a validated release. |
| `ci / change-safety` | Compare the PR against its merge base and flag deletion/rename or substantial replacement of firmware, board configuration, tests, workflows, release definitions, and safeguards for explicit human review. Exercise deletion and legitimate rename/refactor cases in tests for the checker. A machine check must not silently approve such changes: use a documented, auditable reviewer-approved exception for intentional changes, with a rerun on the final commit. The exception must be tied to the exact head SHA and verified independently of PR-controlled code; a PR author's label or checklist alone is insufficient. |

Use least-privilege read-only tokens, pinned action revisions, no secrets or
privileged `pull_request_target` execution of PR code, and ephemeral runners.
Ensure the entrypoint job consumes the ELF produced by the same PR build, not
a stale cached artifact; pin and verify artifact handling too. Avoid caching
untrusted executable dependencies across trust boundaries. Dependency policy
and artifact checksums need a reviewed source of truth and an update process:
the existing LVGL range and platform URL are not a complete lockfile.

File-size or line-count changes may be reported as review signals only.
Neither they nor a baseline source hash can replace compilation, behavior
tests, or review, and neither should prevent legitimate code moves.
CI cannot prove display, touch, C6 radio, or boot behavior on real hardware;
retain a documented manual Home -> Terminal -> `version` -> Home check and
relevant device checks before a hardware release.

## Administrator configuration (not changed by this PR)

1. After restoration and implementation yield observed, unique passing
   checks, protect `main` with a ruleset or branch protection requiring the
   five exact statuses above on the latest merge result. Bind checks to the
   trusted Actions app where supported; require branches current or use a
   merge queue with the same checks. Verify behavior on a test PR before
   relying on enforcement.
2. Require PRs and at least one independent approval; dismiss stale approvals
   or require approval of the most recent reviewable push, and require
   resolved conversations. Add a reviewed `CODEOWNERS` file in a later PR
   naming available maintainers for firmware, build, CI, tests and release
   paths; enable required code-owner review. Ensure ownership changes cannot
   self-approve. Confirm that named owners have the required access and
   availability.
3. Restrict direct pushes and bypass actors, apply protections to administrators
   where supported, and prohibit force pushes and branch deletion. Protect
   release tags against unauthorized update/deletion with tag rules where
   available. Record and review any emergency bypass separately; review the
   effective rules, permissions and audit log periodically.
4. Configure Actions access to verified dependencies and confirm runner,
   ruleset, code-owner and private/fork PR capabilities for this repository's
   plan. Decide a trusted, credential-free release process before adding
   release assets: a release workflow should rebuild the tagged commit,
   validate its manifest and asset checksums, and require authorized review
   before publication. Do not publish private profile builds.

Required checks enforce the proposed controls only after both workflow changes
and repository settings are installed. This document changes neither.
