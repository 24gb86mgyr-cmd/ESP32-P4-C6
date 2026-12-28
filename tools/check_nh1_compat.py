#!/usr/bin/env python3
"""Cross-language fixture check against an explicitly supplied JANUS protocol.py.
This does not connect to hardware, load credentials, or modify JANUS files.
"""
import argparse
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("server_protocol", type=Path)
    args = ap.parse_args()
    repo = Path(__file__).resolve().parents[1]
    spec = importlib.util.spec_from_file_location("janus_nh1", args.server_protocol)
    if spec is None or spec.loader is None:
        raise SystemExit("Invalid protocol module")
    protocol = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(protocol)
    with tempfile.TemporaryDirectory() as tmp:
        exe = str(Path(tmp) / "nh1-interop")
        subprocess.run(["c++", "-std=c++14", "-Wall", "-Wextra", "-Werror",
                        "-I" + str(repo / "src"), str(repo / "tests/nh_nexus_interop.cpp"),
                        "-o", exe], check=True)
        requests = subprocess.check_output([exe, "requests"]).splitlines(keepends=True)
        failures = 0
        for raw, op in zip(requests, ("PING", "STATUS", "NEXUS_STATUS", "C5_STATUS"), strict=True):
            try:
                assert protocol.parse_request(raw) == ("1234ABCD", op)
                print(f"Request {op}: PASS")
            except Exception as exc:
                failures += 1
                print(f"Request {op}: FAIL ({type(exc).__name__})")
        cases = [("OK", {"pong": True}),
                 ("OK", {"v": 1, "service": "NH-NEXUS", "ready": True}),
                 ("OK", {"online": True, "uptime_s": 120}),
                 ("OK", {"online": True, "fw": "candidate", "profile": "zigbee"}),
                 ("OK", {"name": "café"}),
                 ("OK", {"data": "x" * 1013}),
                 ("ERR", {"code": "TIMEOUT"})]
        for result, payload in cases:
            frame = protocol.build_response("1234ABCD", result, payload)
            got = subprocess.check_output([exe], input=frame).decode("utf-8")
            status, body = got.split(" ", 1)
            assert status == result and json.loads(body) == payload
        print(f"Response vectors: {len(cases)}/{len(cases)} PASS")
        return bool(failures)

if __name__ == "__main__":
    raise SystemExit(main())
