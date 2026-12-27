#!/usr/bin/env python3
"""Wire nh_shell_install into R01.6.7 main.cpp without replacing the file wholesale.

Requires R01.6.7 baseline (blob 023254ba).
Usage: python3 tools/wire_nh_shell.py src/main.cpp
"""
import sys
from pathlib import Path

INCLUDE = '#include "WifiStation.h"\n'
INCLUDE_NH = '#include "WifiStation.h"\n#include "NhShell.h"\n'

MARKER = 'nh_shell_install('
OLD_TAIL = (
    'append("wEXP-32\\nFork of geo-tp ESP32-Bit-Pirate v1.9 (MIT)\\n\\n'
    'P4 / C6 - Remote C5 - Remote Pi\\nls -Al | help | manual | alias | about\\n'
    'Touch the input field to type.\\n\\n");serialPrompt();}'
)
NEW_TAIL = (
    'append("wEXP-32\\nFork of geo-tp ESP32-Bit-Pirate v1.9 (MIT)\\n\\n'
    'P4 / C6 - Remote C5 - Remote Pi\\nls -Al | help | manual | alias | about\\n'
    'Touch the input field to type.\\n\\n");'
    'nh_shell_install(s,title,toggle,out,prompt,in,kb);'
    'serialPrompt();}'
)

def main():
    path = Path(sys.argv[1] if len(sys.argv) > 1 else 'src/main.cpp')
    text = path.read_text()
    if MARKER in text:
        print('already wired', path)
        return
    if INCLUDE not in text:
        raise SystemExit('WifiStation include not found')
    if OLD_TAIL not in text:
        raise SystemExit('setup tail not found — wrong baseline?')
    text = text.replace(INCLUDE, INCLUDE_NH, 1)
    text = text.replace(OLD_TAIL, NEW_TAIL, 1)
    path.write_text(text)
    print(f'wired {path} ({len(text)} bytes)')

if __name__ == '__main__':
    main()
