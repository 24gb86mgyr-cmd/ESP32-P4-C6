#!/usr/bin/env python3
"""Capture a complete P4 evidence snapshot over USB or validate a saved transcript.

No wireless commands, credentials, raw serial logs, or automatic uploads.
"""
import argparse
import hashlib
import json
import os
import re
import sys
import tempfile
import time
from datetime import datetime, timezone
from pathlib import Path

HEADER = re.compile(r"EDGE_EVIDENCE=1 BOOT=([0-9A-F]{8}) SNAP=(\d{1,10}) COUNT=(\d{1,2}) PAGES=(\d) DROPPED=(\d{1,10})")
END = re.compile(r"EDGE_EVIDENCE_END BOOT=([0-9A-F]{8}) SNAP=(\d{1,10}) COUNT=(\d{1,2})")
ROW = re.compile(r"EV\|([0-9]{1,20}(?:\|[0-9]{1,20}){9})")
FIELDS = ("seq", "ms", "heap", "adc", "flags", "faults", "packets", "satellites", "c5Failures", "surveyCount")
MAXIMA = (2**32-1, 2**64-1, 2**32-1, 65535, 65535, 2**32-1, 2**32-1, 255, 255, 255)
MAX_INPUT = 1024 * 1024


class InvalidSnapshot(ValueError):
    pass


def parse_export(text):
    """Fail closed on partial, duplicate, or inconsistent records."""
    if len(text) > MAX_INPUT:
        raise InvalidSnapshot("Transcript exceeds 1 MiB")
    header = None
    rows = []
    block = []
    complete = False
    for line in text.splitlines():
        line = line.strip()
        h = HEADER.fullmatch(line)
        e = END.fullmatch(line)
        r = ROW.fullmatch(line)
        if h:
            if header is not None:
                raise InvalidSnapshot("Multiple snapshot headers; capture one export")
            boot, snap, count, pages, dropped = h.groups()
            header = dict(boot=boot, snapshot=int(snap), count=int(count),
                          pages=int(pages), dropped=int(dropped))
            if (not 1 <= header["snapshot"] <= 2**32-1 or
                    not 1 <= header["count"] <= 64 or
                    header["pages"] != (header["count"] + 7)//8 or
                    header["dropped"] > 2**32-1 or boot == "00000000"):
                raise InvalidSnapshot("Invalid snapshot metadata")
            block.append(line)
        elif r:
            if header is None or complete:
                raise InvalidSnapshot("Evidence row outside snapshot")
            values = [int(v) for v in r.group(1).split("|")]
            if any(v > m for v, m in zip(values, MAXIMA)):
                raise InvalidSnapshot("Evidence field outside wire range")
            if len(rows) >= header["count"]:
                raise InvalidSnapshot("Too many evidence rows")
            if rows and (values[0] != (rows[-1]["seq"]+1) % (2**32)
                         or values[1] < rows[-1]["ms"]):
                raise InvalidSnapshot("Sequence gap or reversed monotonic clock")
            rows.append(dict(zip(FIELDS, values)))
            block.append(line)
        elif e:
            if header is None or complete:
                raise InvalidSnapshot("End marker without one active snapshot")
            boot, snap, count = e.groups()
            if (boot != header["boot"] or int(snap) != header["snapshot"]
                    or int(count) != header["count"] or len(rows) != header["count"]):
                raise InvalidSnapshot("End marker/count mismatches snapshot")
            block.append(line)
            complete = True
        elif line.startswith(("EV|", "EDGE_EVIDENCE_END", "EDGE_EVIDENCE=1 BOOT=")):
            raise InvalidSnapshot("Malformed evidence line")
    if not complete:
        raise InvalidSnapshot("Incomplete export; no archive written")
    canonical = ("\n".join(block) + "\n").encode("ascii")
    return {"schema": "NH-P4-EVIDENCE-1", **header, "rows": rows,
            "source_sha256": hashlib.sha256(canonical).hexdigest()}


def capture(port, timeout):
    try:
        import serial
    except ImportError as e:
        raise RuntimeError("Install pyserial: python3 -m pip install pyserial") from e
    # Existing raw USB terminal; no automatic mode selection or credential handling.
    device = serial.Serial(port=None, baudrate=115200, timeout=0.2, write_timeout=2,
                           exclusive=True)
    device.port = port
    device.dtr = False
    device.rts = False
    device.open()
    with device:
        device.reset_input_buffer()
        device.write(b"LAB EVIDENCE EXPORT\r")
        deadline = time.monotonic() + timeout
        data = bytearray()
        while time.monotonic() < deadline:
            data.extend(device.read(4096))
            if len(data) > MAX_INPUT:
                raise InvalidSnapshot("Serial response exceeded 1 MiB")
            # Parse only once the complete end-marker line has arrived.
            if re.search(rb"(?:^|\n)EDGE_EVIDENCE_END [^\r\n]+[\r\n]", data):
                return data.decode("utf-8", errors="replace")
        raise InvalidSnapshot("Timed out waiting for export; close serial monitors and ensure P4 is at an idle command prompt")


def save_new(path, report):
    path = Path(path).expanduser()
    path.parent.mkdir(parents=True, exist_ok=True)
    report = {**report, "archived_utc": datetime.now(timezone.utc).isoformat()}
    # Private temp file, fsync and hard-link commit; never overwrite an archive.
    fd, temporary = tempfile.mkstemp(prefix=".p4-evidence-", dir=path.parent)
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as stream:
            json.dump(report, stream, indent=2)
            stream.write("\n")
            stream.flush()
            os.fsync(stream.fileno())
        os.link(temporary, path)
    finally:
        os.unlink(temporary)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    source = p.add_mutually_exclusive_group(required=True)
    source.add_argument("--port", help="Idle P4 USB-Serial/JTAG device")
    source.add_argument("--input", type=Path, help="Saved export transcript")
    p.add_argument("--out", type=Path, required=True, help="New JSON archive path")
    p.add_argument("--timeout", type=float, default=15, help="USB response deadline, seconds")
    args = p.parse_args(argv)
    if not 1 <= args.timeout <= 60:
        p.error("timeout must be 1–60 seconds")
    try:
        if args.port:
            text = capture(args.port, args.timeout)
        else:
            with args.input.open("rb") as f:
                raw = f.read(MAX_INPUT + 1)
            if len(raw) > MAX_INPUT:
                raise InvalidSnapshot("Transcript exceeds 1 MiB")
            text = raw.decode("utf-8", errors="replace")
        report = parse_export(text)
        save_new(args.out, report)
        print(f"Saved {report['count']} validated evidence records; boot {report['boot']}, snapshot {report['snapshot']}")
        print(f"SHA-256 {report['source_sha256']}")
    except (OSError, ValueError, RuntimeError) as exc:
        print(f"Evidence capture failed: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
