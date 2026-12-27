#!/usr/bin/env python3
"""Fail if src/main.cpp is truncated or missing markers. Integrated candidates may grow."""
from __future__ import annotations
import hashlib, sys
from pathlib import Path
MAIN = Path("src/main.cpp")
MIN_BYTES = 20_000
REQUIRED = ("wEXP-32", "R01.6", "lvgl_glue_start", "void setup(", "void loop(")
FORBIDDEN = ("entrypoint truncated", "RESTORE REQUIRED", "placeholder main")
def main() -> int:
    if not MAIN.is_file():
        print("FAIL: missing"); return 1
    data = MAIN.read_bytes()
    text = data.decode("utf-8", errors="replace")
    blob = hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
    print(f"src/main.cpp bytes={len(data)} blob={blob}")
    if len(data) < MIN_BYTES:
        print("FAIL: truncated"); return 1
    for m in FORBIDDEN:
        if m.lower() in text.lower():
            print("FAIL: stub", m); return 1
    missing = [m for m in REQUIRED if m not in text]
    if missing:
        print("FAIL: missing", missing); return 1
    print("PASS"); return 0
if __name__ == "__main__":
    sys.exit(main())
