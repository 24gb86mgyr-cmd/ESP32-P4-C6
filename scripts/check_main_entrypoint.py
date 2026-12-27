#!/usr/bin/env python3
"""Fail if src/main.cpp is truncated, stubbed, or missing WEXP markers.

Recovery baseline blob 023254ba is 25082 bytes. Integrated candidates may grow.
This check enforces structural integrity, not exact size equality.
"""
from __future__ import annotations
import hashlib
import sys
from pathlib import Path

MAIN = Path("src/main.cpp")
MIN_BYTES = 20_000  # stubs have been 24–56 bytes
REQUIRED_MARKERS = (
    "wEXP-32",
    "R01.6",
    "lvgl_glue_start",
    "void setup(",
    "void loop(",
)
FORBIDDEN_STUB_MARKERS = (
    "entrypoint truncated",
    "RESTORE REQUIRED",
    "placeholder main",
)

def main() -> int:
    if not MAIN.is_file():
        print(f"FAIL: {MAIN} missing")
        return 1
    data = MAIN.read_bytes()
    text = data.decode("utf-8", errors="replace")
    blob = hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
    print(f"src/main.cpp bytes={len(data)} blob={blob}")

    if len(data) < MIN_BYTES:
        print(f"FAIL: size {len(data)} < {MIN_BYTES} (likely truncated entrypoint)")
        return 1
    for m in FORBIDDEN_STUB_MARKERS:
        if m.lower() in text.lower():
            print(f"FAIL: forbidden stub marker present: {m!r}")
            return 1
    missing = [m for m in REQUIRED_MARKERS if m not in text]
    if missing:
        print(f"FAIL: missing markers: {missing}")
        return 1
    if "nh_shell_install" in text:
        print("NOTE: NhShell integration present (expected growth above recovery blob)")
    elif blob.startswith("023254ba"):
        print("NOTE: exact recovery baseline blob")
    print("PASS: entrypoint structural integrity")
    return 0

if __name__ == "__main__":
    sys.exit(main())
