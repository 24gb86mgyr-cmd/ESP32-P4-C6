# Wiring guard status (P4)

`tools/wire_nh_features.py --check`, its unit test `tests/test_nh_wire.py`, and
`scripts/check_main_entrypoint.py` are repository guards. Their current state on
this branch is recorded here so review can distinguish it from the A2 change.

## Observed state

- `tests/test_nh_wire.py` fails with `missing/ambiguous anchor:
  'lvgl_glue_handler();\n    if(entry!=Entry::None) {'`.
- `tools/wire_nh_features.py --check` fails with `partially wired source;
  reconcile manually`.

## Pre-existing, not caused by A2

Both failures reproduce in a clean clone at the untouched branch tip
(`argus/uplink-r03-p4-tls` at `9d7a912`) and at `main` (`0deae4b`), with no A2
files present. The guard expects anchor text that the already-wired `main.cpp`
no longer contains, so it cannot pass on that file regardless of A2.

## Gate

A2 does not modify the guard, its anchors, or the wired hook lines. The A2
insertion is additive: two includes, the navigation adapter and mirror pump
beside the existing uplink session helpers, and one call in `loop()` after the
uplink pump. Until the guard is reconciled by its owner, no candidate that
touches `src/main.cpp` should be merged on the strength of this guard alone;
`scripts/check_main_entrypoint.py` passes and is the check that still exercises
the entrypoint markers.
