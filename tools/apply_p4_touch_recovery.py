#!/usr/bin/env python3
"""Apply the P4 touch recovery candidate to an existing private AUTO1 build."""
from pathlib import Path
import subprocess
import sys
import shutil

repo = Path(sys.argv[1]).resolve()
target = Path.cwd()
ref = "FETCH_HEAD"
paths = (
    "vendor/guition-bsp/src/board_p4.c",
    "lib/esp_lcd_touch_gt911/esp_lcd_touch_gt911.c",
    "src/lvgl_glue.c",
)
main = target / "src/main.cpp"
assert (target / "src/WexpWifiProfile.h").is_file(), "Private Wi-Fi profile missing"
source = main.read_text()
assert ("AUTO1" in source or "TOUCH1" in source) and "nh_shell_install(" in source, "Expected AUTO1 integration"
updates = {}
for path in paths:
    assert (target / path).is_file(), path
    updates[path] = subprocess.check_output(
        ["git", "-C", str(repo), "show", ref + ":" + path], text=True
    )
if "P4_TOUCH_RECOVERY" not in source:
    marker = " cmd.replace('\\t',' ');"
    assert source.count(marker) == 1, "Unexpected command handler"
    source = source.replace(marker, r'''
 // P4_TOUCH_RECOVERY: USB navigation remains available from Home.
 if (fromUSB && cmd.equalsIgnoreCase("ui terminal")) {
     nh_shell_open_terminal();
     layout(true);
     Serial.println("[UI] Terminal and keyboard open");
     serialPrompt();
     return;
 }
 if (fromUSB && cmd.equalsIgnoreCase("ui home")) {
     nh_shell_show_home();
     Serial.println("[UI] Home open");
     serialPrompt();
     return;
 }
''' + marker, 1)
    marker = "void loop(){if(!out){delay(100);return;}lvgl_glue_handler();"
    assert source.count(marker) == 1, "Unexpected LVGL loop"
    source = source.replace(marker, marker + r'''
    // Retry the existing embedded profile after a failed connection.
    static unsigned long lastRetry = 0;
    if (millis() - lastRetry >= 30000) {
        lastRetry = millis();
        if (WiFi.status() != WL_CONNECTED) {
            String result;
            wifiStationCommand("connect", "", result);
            Serial.println(result);
        }
    }
''', 1)
    if "#include <WiFi.h>" not in source:
        source = "#include <WiFi.h>\n" + source
    source = source.replace("R01.6.7-AUTO1", "R01.6.7-TOUCH1")
updates["src/main.cpp"] = source
backup = target / ".p4-touch-backup"
for path, content in updates.items():
    dst = target / path
    save = backup / path
    save.parent.mkdir(parents=True, exist_ok=True)
    if not save.exists():
        shutil.copy2(dst, save)
    dst.write_text(content)
print("Touch recovery applied. Private profile preserved.")
