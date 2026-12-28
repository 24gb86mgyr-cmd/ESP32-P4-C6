# P4 / USB evidence archive (ARGUS)
This increment ports the ADV evidence workflow to P4 without relying on
Wi-Fi, BLE, C5, NEXUS, or a filesystem on the target. It leaves the Home
shell, terminal entrypoint, touch driver, and radio implementation alone.

## Capture
At an idle P4 terminal prompt, `LAB EVIDENCE EXPORT` (or `NH EVIDENCE EXPORT`)
freezes the existing 64-record journal and emits a single header, all
records in sequence, and a matching end marker. The SYSTEM panel also
provides EV EXPORT. The existing SNAPSHOT/PAGE commands are unchanged.
Use only an isolated trusted serial session; do not share raw serial logs.

From a Mac with the new candidate running, close any serial monitor and run:
```sh
python3 tools/p4_evidence.py --port /dev/cu.usbmodem1101 \
  --out "$HOME/WEXP-Backups/evidence-$(date +%Y%m%d-%H%M%S).json"
```
Requires pyserial (included with esptool in many installations). Or record
one complete export with your existing monitor and use:
```sh
python3 tools/p4_evidence.py --input saved-export.txt --out evidence.json
```

The archive uses the ADV EV field order, checks boot/snapshot consistency,
exact record count, numeric field ranges, contiguous sequences (including
32-bit rollover), monotonic timestamps, and completion. It contains only
parsed evidence, not command history, Wi-Fi profiles, or the input
transcript. It is written privately and never overwrites an existing file.
The SHA-256 is a checksum of the normalized received evidence, not device
attestation. It cannot prove that measurements are truthful or authenticate
the serial source. Timestamps are boot-relative. Unknown fields remain
unknown; no synthesized measurements. No upload or automatic connection.

The patch also replaces the four unsupported em-dash glyphs in panel
subtitles with ASCII hyphens. Font, placement, palette and Home geometry
are unchanged. This addresses the observed U+2014 warning source, not
the C6 connection failure.

## Qualification
- Host tests: native NH evidence/bridge tests, 4C2 parser, and Python
  archive parser tests (partial, invalid, duplicate, sequence wrap,
  private file mode, no overwrite).
- PlatformIO target: jc4880p4; private profile excluded.
- Runtime USB/visual acceptance remains pending hardware. No flash requested.
- Merge this non-radio commit independently of any C6 recovery candidate.
