#!/usr/bin/env python3
"""Build the current WEXP checkout privately. No upload unless --port and FLASH."""
import argparse
import getpass
import glob
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", help="P4 USB port, e.g. /dev/cu.usbmodem101")
    parser.add_argument("--no-profile", action="store_true", help="skip credentials and use touchscreen setup")
    parser.add_argument("--uplink-header", type=Path, default=ROOT/"include/UplinkLocal.h", help="Existing private header matching ADV")
    parser.add_argument("--no-uplink", action="store_true", help="Explicitly build without ADV transport")
    args = parser.parse_args()
    if not args.no_uplink and not args.uplink_header.is_file():
        raise SystemExit("Matching ADV PSK header required; use --no-uplink only for standalone builds.")
    pio = shutil.which("pio") or shutil.which("platformio") or str(Path.home()/".platformio/penv/bin/pio")
    if not Path(pio).is_file():
        raise SystemExit("PlatformIO missing. Start in the PlatformIO terminal.")
    if args.port and args.port not in glob.glob("/dev/cu.usbmodem*"):
        raise SystemExit("P4 port unavailable. Check the USB connection.")
    os.umask(0o077)
    if not args.no_profile:
        ssid = input("Wi-Fi network name: ").encode()
        password = getpass.getpass("Wi-Fi password (hidden): ").encode()
        if not (1 <= len(ssid) <= 32 and 8 <= len(password) <= 63) or b"\0" in ssid+password:
            raise SystemExit("Use a 1-32 byte SSID and an 8-63 byte passphrase.")
    with tempfile.TemporaryDirectory(prefix="wexp-") as tmp:
        root = Path(tmp)
        for name in ("platformio.ini", "lv_conf.h"):
            shutil.copyfile(ROOT/name, root/name)
        for name in ("lib", "vendor", "src"):
            shutil.copytree(ROOT/name, root/name)
        (root/"include").mkdir(mode=0o700)
        if not args.no_uplink:
            shutil.copyfile(args.uplink_header, root/"include/UplinkLocal.h")
        if not args.no_profile:
            with (root/"include/WexpWifiProfile.h").open("x") as f:
                for name, value in (("wifiSsid", ssid), ("wifiPassword", password)):
                    encoded = "".join("\\%03o" % byte for byte in value)
                    f.write(f'static constexpr char {name}[] = "{encoded}";\n')
        build = [pio, "run", "-e", "jc4880p4"]
        subprocess.run(build, cwd=root, check=True)
        image = (root/".pio/build/jc4880p4/firmware.bin").read_bytes()
        required = [b"wEXP-32 R01.6.7"]
        if not args.no_profile:
            required.extend([ssid+b"\0", password+b"\0"])
        if not all(token in image for token in required):
            raise SystemExit("Image or profile mismatch. No upload.")
        print("ADV transport header supplied." if not args.no_uplink else "ADV transport explicitly disabled.")
        print("R01.6.7 verified. No built-in profile." if args.no_profile else
              "R01.6.7 and profile bytes verified. The image contains the password.")
        if not args.port:
            print("Build check only. Temporary image will be removed.")
            return
        if input(f"Type FLASH to upload to {args.port}, or Enter to cancel: ") != "FLASH":
            return
        if shutil.which("lsof") and subprocess.run(["lsof", args.port], stdout=subprocess.DEVNULL).returncode == 0:
            raise SystemExit("Close Web Serial and serial monitors first.")
        subprocess.run(build+["-t", "upload", "--upload-port", args.port], cwd=root, check=True)
        print("After reboot, enter m 14 then profile. Use setup on the touchscreen to change it.")


if __name__ == "__main__":
    main()
