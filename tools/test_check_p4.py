"""Run with python3 tools/test_check_p4.py on a Mac or Linux host."""
import unittest
from unittest.mock import patch
import check_p4 as check


class ConsoleChecks(unittest.TestCase):
    def test_missing_profile(self):
        for hint in ("", ". Type setup, enter SSID and password on touchscreen, then c."):
            data = ("[Wi-Fi] No local Wi-Fi profile configured" + hint + "\r\n").encode()
            self.assertRegex(data, check.LINK)

    def test_scan(self):
        for msg, result in [
            ("Configured network not seen", "completed"),
            ("Scan failed, rc=-2", "failed rc=-2"),
            ("Passive scan started", "started, completion timed out"),
            ("Visible access points: 4 (no local profile)", "completed"),
            ("Scan in progress", "busy"),
            ("Could not start scan worker", "worker start failed"),
        ]:
            with self.subTest(msg=msg):
                report = {}
                check.scan_result(("[Wi-Fi] " + msg + "\r\n").encode(), report)
                self.assertEqual(report["Scan"], result)
                if "not seen" in msg:
                    self.assertEqual(report["Runtime profile"], "SSID configured")
                if "no local" in msg:
                    self.assertEqual(report["Runtime profile"], "absent")

    def test_driver_and_status_are_distinct(self):
        self.assertEqual(check.disconnect_reasons(b"Connection failed, status 6"), ["none captured"])
        self.assertEqual(check.disconnect_reasons(b"Reason: 201 - NO_AP_FOUND"), ["201 NO_AP_FOUND"])

    def test_terminal(self):
        import os
        import pty
        for patchlevel in (3, 4, 5, 6):
            with self.subTest(patchlevel=patchlevel):
                replies = {
                    "\x03": "HIZ> ", "version": "wEXP-32 R01.6."+str(patchlevel),
                    "Ls-Al": "26. WEXP", "ALIAS S": "s = status", "m 14": "WIFI selected",
                    "s": "[Wi-Fi] Disconnected", "x": "HIZ> ",
                    ("scan profile" if patchlevel>=5 else "scan"): "[Wi-Fi] Configured network not seen",
                    "c": "[Wi-Fi] Connection failed, status 6",
                    "diag": "[Wi-Fi] Events since connect: association unobserved, IP unobserved\r\n"
                            "[Wi-Fi] Last disconnect reason 201 NO_AP_FOUND\r\nWIFI> ",
                }
                def reply(fd, cmd, *args):
                    return (replies[cmd]+"\r\n").encode()
                a,b = pty.openpty()
                try:
                    with patch.object(check, "exchange", side_effect=reply), patch("time.sleep"):
                        report = check.probe(os.ttyname(b), True)
                finally:
                    os.close(a)
                    os.close(b)
                self.assertEqual(report["Connect command"], "connection failed, status 6")
                if patchlevel >= 4:
                    self.assertFalse(report["Association event seen"])
                    self.assertEqual(report["Last recorded disconnect"], "201 NO_AP_FOUND")
                else:
                    self.assertNotIn("Last recorded disconnect", report)


if __name__ == "__main__":
    unittest.main()
