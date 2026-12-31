# Host Regression Harness Outline — ADV / P4 Parity
# Run with: g++ -std=c++17 -I. tests/parity_host.cpp -o /tmp/parity && /tmp/parity

## Goals
- Verify shared command normalization produces identical canonical forms.
- Confirm evidence journal sampling and page readout match ADV schema.
- Ensure no accidental interpreter replacement or credential leakage.

## Test Cases (to implement)
1. normalize("help") → "HELP"
2. expand("h") → "HELP"
3. expand("lep 1") → "LAB EVIDENCE PAGE 1"
4. EvidenceJournal: sample 65 times → dropped counter increments, pages() == 8
5. C5 allowlist rejects unknown commands; accepts PING/STATUS/MESH CAPS
6. privateTarget rejects public IPs; accepts 192.168.x.x

## Build Results (prior)
- P4 target (jc4880p4): PASS, app ~1.3 MB, RAM 21.2% (from existing ADV-P4-PORT.md)
- Host tests: nh_port_test, nh_fourcast2_test previously PASS

## Outstanding Blockers
- Full PlatformIO toolchain not present in this environment for fresh compile.
- CHANNEL 6 (Night-Heron-SENTINEL#6) is the coordination point; post status there.
- Authenticated pairing and PHOSPHOR NEON must be regression-tested on hardware by ARGUS/HERON.
- SURVEY/FIELD/WEB remain missing; NFC/LoRa/GNSS hardware-inapplicable.
- All classifications are source-inspected unless explicitly marked as prior host-test or build result.
