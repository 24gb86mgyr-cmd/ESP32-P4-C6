#!/usr/bin/env python3
"""Wire NH feature backends and panels into the existing phosphor Home/Terminal.

Run in a clean worktree after JANUS changes. Both source files are validated
before either is modified. Missing/ambiguous/partial anchors fail closed.
"""
import argparse
from pathlib import Path
import os
import tempfile

WIRING = (
    ("#include \"WifiStation.h\"\n#include \"nh_port/NexusBle.h\"\n",
     "#include \"WifiStation.h\"\n#include \"nh_port/NhPort.h\"\n#include \"nh_port/NexusBle.h\"\n#include \"nh_port/NhPanel.h\"\n"),
    ("static void append(String s, bool mirror=true){logbuf+=s;",
     "static void append(String s, bool mirror=true){nhPanelAppend(s);logbuf+=s;"),
    ("    if(nexusBootPending)wifiStationCancelBootJoin();\n",
     "    if(nexusBootPending)wifiStationCancelBootJoin();\n    nhPortBegin();\n"),
    (" if(!selecting && nexusDispatch(verb,args)){}\n else if(verb==\"setup\" && !selecting && (mode==14 || mode==26)){",
     " if(!selecting && nexusDispatch(verb,args)){}\n else if(!selecting && nhPortCommand(verb,args,modeOutput)){append(modeOutput);if(verb==\"nh\"&&args.equalsIgnoreCase(\"netinfo\"))append(nhNexusLinkStatus());}\n else if(verb==\"setup\" && !selecting && (mode==14 || mode==26)){"),
    ("    nh_shell_install(s, title, toggle, out, prompt, in, kb, nh_layout);\n",
     "    nh_shell_install(s, title, toggle, out, prompt, in, kb, nh_layout);\n    nhPanelInstall(s, [](const char *command){uplinkLocalAction();execute(String(command));});\n"),
    ("    refreshUplinkIdleControl();\n    if(entry!=Entry::None) {",
     "    refreshUplinkIdleControl();\n    nhPanelTick();\n    static uint32_t nhPollAt=0;\n    if(uint32_t(millis()-nhPollAt)>=250){nhPollAt=millis();nhPortTick(bleReady&&ble_gap_disc_active());}\n    if(entry!=Entry::None) {"),
)
SHELL_WIRING = (
    ('extern "C" void nh_shell_show_home(void) {\n  if (!installed || !home_root) return;\n',
     'extern "C" void nh_shell_show_home(void) {\n  if (!installed || !home_root) return;\n  nhPanelDeactivate();\n'),
    ('extern "C" void nh_shell_open_terminal(void) {\n  if (!installed || !home_root) return;\n',
     'extern "C" void nh_shell_open_terminal(void) {\n  if (!installed || !home_root) return;\n  nhPanelDeactivate();\n'),
    ('#include "NhShell.h"\n', '#include "NhShell.h"\n#include "nh_port/NhPanel.h"\n'),
    ('void on_home(lv_event_t *e) {',
     'void on_open_module(lv_event_t *e) {\n'
     '  nhPanelOpen(static_cast<unsigned>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e))));\n'
     '}\n\nvoid on_home(lv_event_t *e) {'),
    ('if (def.live && cb) lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);',
     'if (cb) lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(index)));'),
    ('label_at(btn, def.live ? "READY" : "PENDING", 158, 10, &lv_font_unscii_8,',
     'label_at(btn, def.live ? "READY" : cb ? "OPEN" : "PENDING", 158, 10, &lv_font_unscii_8,'),
    ('if (def.live) label_at(btn, "TAP TO OPEN  >", 14, 110, &lv_font_unscii_8, 0x36ff98);',
     'if (cb) label_at(btn, "TAP TO OPEN  >", 14, 110, &lv_font_unscii_8, 0x36ff98);'),
    ('make_card(home_root, kCards[i], i == 0 ? on_open_terminal : nullptr,',
     'make_card(home_root, kCards[i], i == 0 ? on_open_terminal : on_open_module,'),
)
def apply(source, pairs):
    if all(source.count(after) == 1 for _,after in pairs):
        return source
    if any(after in source for _,after in pairs):
        raise ValueError("partially wired source; reconcile manually")
    for before,_ in pairs:
        if source.count(before)!=1:
            raise ValueError(f"missing/ambiguous anchor: {before!r}")
    for before,after in pairs:
        source=source.replace(before,after,1)
    return source

def wire(source):
    if len(source.encode())<20_000 or 'wEXP-32' not in source:
        raise ValueError("entrypoint is not the full WEXP terminal")
    if source.count('lvgl_glue_handler();')!=1:
        raise ValueError("expected a single existing LVGL handler")
    return apply(source,WIRING)

def wire_shell(source):
    if '0x090515' not in source or 'neon_icon' not in source:
        raise ValueError("expected current phosphorescent Home, not an older shell")
    return apply(source,SHELL_WIRING)

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--root',type=Path,default=Path(__file__).resolve().parents[1])
    parser.add_argument('--check',action='store_true',help='verify all hooks are already present')
    args=parser.parse_args()
    changes=[]
    for name,fn in [('main.cpp',wire),('NhShell.cpp',wire_shell)]:
        path=args.root/'src'/name
        original=path.read_text();candidate=fn(original)
        if candidate!=original: changes.append((path,candidate))
    if args.check and changes: raise SystemExit('NH feature hooks not yet installed')
    for path,candidate in changes:
        with tempfile.NamedTemporaryFile('w',dir=path.parent,delete=False) as f:
            f.write(candidate);tmp=Path(f.name)
        os.chmod(tmp,path.stat().st_mode & 0o777)
        tmp.replace(path)
    if changes: print('Applied exact NH backend and panel hooks; review git diff before committing.')
    else: print('NH feature hooks present; no change.')
if __name__=='__main__': main()
