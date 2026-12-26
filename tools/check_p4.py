#!/usr/bin/env python3
"""WEXP R01.6.3 through R01.6.7. Diagnostics only. ATHENA recommends a follow-up check."""
import argparse, glob, http.client, json, os, re, select, shutil, subprocess
import sys, termios, time, tty


TARGETS = ("wEXP-32 R01.6.3", "wEXP-32 R01.6.4", "wEXP-32 R01.6.5", "wEXP-32 R01.6.6", "wEXP-32 R01.6.7")

def athena(report):
    # Constrain both the request and the displayed advice. Never forward serial text.
    choices = {"usb":"Check version in Web Serial at 115200 baud.",
               "repeat":"Repeat the diagnostic once with other serial monitors closed."}
    if report["Mode 14"]=="selected":
        choices["status"]="Check the current link with m 14 then s."
        if report["Runtime profile"]=="absent":
            choices["build"]="Verify the local profile used for the installed image."
        elif report["Link"]!="connected with IP":
            choices["station"]="Confirm the intended network is available on 2.4 GHz."
    conn=http.client.HTTPConnection("127.0.0.1",11434,timeout=30)
    try:
        request=dict(model="athena:latest",stream=False,think=False,
                     format={"type":"string","enum":list(choices)},
                     prompt="Choose one next check for WEXP. Return its JSON key only. "
                     +json.dumps([report,choices]))
        conn.request("POST","/api/generate",json.dumps(request),{"Content-Type":"application/json"})
        response=conn.getresponse()
        if response.status!=200:
            raise ValueError()
        key=json.loads(json.loads(response.read())["response"])
        print("ATHENA suggests:", choices[key])
    except (OSError,ValueError,KeyError,TypeError,http.client.HTTPException):
        print("No validated ATHENA recommendation. Device results above stand independently.")
    finally:
        conn.close()

def exchange(fd,cmd,pattern,timeout=4):
    termios.tcflush(fd,termios.TCIFLUSH)
    os.write(fd,cmd.encode()+b"\r")
    end=time.monotonic()+timeout
    data=b""
    while time.monotonic()<end:
        if select.select([fd],[],[],0.2)[0]:
            chunk=os.read(fd,4096)
            if not chunk:
                raise OSError("USB disconnected")
            data=(data+chunk)[-16384:]
            if re.search(pattern,data):
                break
    return data

SCAN=rb'\[Wi-Fi\] (?:Configured network (?:visible, strongest signal -?\d+ dBm|not seen)|Visible access points: \d+ \(no local profile\)|Scan failed, rc=-?\d+|Could not start scan worker|Wait for the current operation to finish|Scan in progress)\r?\n'
LINK=rb'\[Wi-Fi\] (?:Connected, IP [\d.]+|Connection failed, status -?\d+|No local Wi-Fi profile configured(?:\. Type setup[^\r\n]*)?|Disconnected|Link dropped|Could not start worker|Scan in progress|An operation is already running|Disconnect failed)\r?\n'

def scan_result(data,r):
    if re.search(SCAN,data) and (b"Configured network visible" in data or b"Configured network not seen" in data):
        r["Runtime profile"]="SSID configured"
        r["Scan"]="completed"
        r["Network"]="seen" if b"Configured network visible" in data else "not seen this scan"
    elif b"(no local profile)" in data:
        r.update({"Runtime profile":"absent","Scan":"completed","Network":"no target configured"})
    elif b"Scan failed, rc=" in data:
        code=re.search(rb'Scan failed, rc=(-?\d+)\r?\n',data)
        r["Scan"]="failed"+(" rc="+code[1].decode() if code else "")
    elif b"Could not start scan worker" in data:
        r["Scan"]="worker start failed"
    elif b"Scan in progress" in data or b"Wait for the current" in data:
        r["Scan"]="busy"
    elif b"UNAVAILABLE" in data:
        r["Scan"]="unsupported command"
    elif b"Passive scan started" in data:
        r["Scan"]="started, completion timed out"
    else:
        r["Scan"]="no recognized result before timeout"

def link_result(data):
    if b"Connected, IP " in data:
        return "connected without IP" if b"IP 0.0.0.0" in data else "connected with IP"
    match=re.search(rb'Connection failed, status (-?\d+)\r?\n',data)
    if match:
        return "connection failed, status "+match[1].decode()
    for label in ("Disconnected","Link dropped","No local Wi-Fi profile configured",
                  "Could not start worker","Scan in progress","An operation is already running",
                  "Disconnect failed","Connecting via hosted C6","Disconnecting"):
        if label.encode() in data:
            return label
    return "unknown"

def disconnect_reasons(data):
    # Arduino-ESP32 3.3.6 STA.cpp logs this separately from WiFi.status().
    # Keep only reason codes and symbolic names, never raw log lines.
    matches=re.findall(rb'\bReason: *(\d{1,3}) *- *([A-Z0-9_]{2,64})\b',data)
    return [code.decode()+" "+name.decode() for code,name in matches][:10] or ["none captured"]

def probe(port,connect=False):
    r={"USB":"not opened","Build profile":"not inspected",
       "Firmware":"unverified","Directory":"untested","Aliases":"untested","Mode 14":"untested",
       "Runtime profile":"unknown","Scan":"untested","Network":"unknown",
       "C6 initialization":"no independent readiness check",
       "Connect command":"not sent","Link":"unknown","Authentication":"not independently verified"}
    fd=None
    try:
        fd=os.open(port,os.O_RDWR|os.O_NOCTTY|os.O_NONBLOCK)
        tty.setraw(fd)
        settings=termios.tcgetattr(fd)
        settings[4]=settings[5]=termios.B115200
        termios.tcsetattr(fd,termios.TCSANOW,settings)
        time.sleep(1.5)
        r["USB"]="opened"
        # Cancel any partial input or outstanding mode selector before sending commands.
        exchange(fd,"\x03",rb'> ',1)
        for _ in range(3):
            data=exchange(fd,"version",rb'wEXP-32 R[\d.]+\r?\n',3)
            version=next((target for target in TARGETS if target.encode() in data.splitlines()), None)
            if version:
                r["Firmware"]=version
                break
        else:
            return r
        for cmd,key,token in [("Ls-Al","Directory",b"26. WEXP"),("ALIAS S","Aliases",b"s = status")]:
            r[key]="confirmed" if token in exchange(fd,cmd,re.escape(token)) else "unconfirmed"
        if b"WIFI selected" not in exchange(fd,"m 14",rb'WIFI selected'):
            r["Mode 14"]="unconfirmed"
            return r
        r["Mode 14"]="selected"
        print("Checking station status and waiting up to 25 seconds for the passive scan...")
        r["Link"]=link_result(exchange(fd,"s",LINK))
        r["Scan"]="requested, no result yet"
        command = "scan profile" if r["Firmware"] in TARGETS[2:] else "scan"
        scan_result(exchange(fd,command,SCAN,25),r)
        if r["Scan"]=="completed":
            r["Link"]=link_result(exchange(fd,"s",LINK))
        if (connect and (r["Scan"]=="completed" or r["Scan"].startswith("failed rc=")) and r["Runtime profile"]!="absent"
                and r["Link"].startswith(("Disconnected","Link dropped","connection failed"))):
            r["Connect command"]="requested"
            data=exchange(fd,"c",LINK,25)
            r["Driver reasons during attempt"]=disconnect_reasons(data)
            r["Connect command"]=link_result(data)
            if b"No local Wi-Fi profile" in data:
                r["Runtime profile"]="absent"
            if b"Connecting via hosted C6" in data and not re.search(LINK,data):
                r["Connect command"]="started, completion timed out"
            r["Link"]=link_result(exchange(fd,"s",LINK))
            if b"Connecting via hosted C6" in data and r["Link"]=="connected with IP":
                r["Authentication"]="station joined and obtained an IP"
        if "connection failed, status 6" in (r["Link"],r["Connect command"]):
            r["Status interpretation"]="6 = disconnected"
        if r["Firmware"] in TARGETS[1:]:
            diag=exchange(fd,"diag",rb"(?s)\[Wi-Fi\] (?:No local SSID configured|Local SSID configured).*?WIFI> ")
            r["Runtime profile"]=("SSID configured" if b"Local SSID configured" in diag else
                                  "absent" if b"No local SSID configured" in diag else r["Runtime profile"])
            reason=re.search(rb'Last disconnect reason (\d{1,3}) ([A-Z0-9_]{2,64})\r?\n',diag)
            r["Last recorded disconnect"]=(" ".join(x.decode() for x in reason.groups())
                                            if reason else "no reason observed in diag")
            if b"Events since connect:" in diag:
                r["Association event seen"]=b"Events since connect: associated" in diag
                r["IP event seen"]=b", IP acquired" in diag
        exchange(fd,"x",rb'HIZ>',2)
    except (OSError,termios.error):
        r["USB"]="open failed or serial session interrupted"
        if r["Scan"]=="requested, no result yet":
            r["Scan"]="interrupted before result"
    finally:
        if fd is not None:
            os.close(fd)
    return r

def choose_port():
    ports=sorted(glob.glob("/dev/cu.usbmodem*"))
    if not ports:
        sys.exit("No USB modem detected. Reconnect the P4 and run the check again.")
    print("USB ports",*ports)
    port=input("Enter the exact P4 port path: ").strip()
    if port not in ports:
        sys.exit("Port not selected.")
    if shutil.which("lsof") and subprocess.run(["lsof",port],stdout=subprocess.DEVNULL).returncode==0:
        sys.exit("Port busy. Close Web Serial and serial monitors first.")
    return port

def main():
    os.umask(0o077)
    parser=argparse.ArgumentParser(description="Check WEXP R01.6.3 through R01.6.7. Default runs diagnostics only.")
    parser.add_argument("--connect",action="store_true",help="try stored profile if disconnected after scan completion or reported scan error")
    parser.add_argument("--offline",action="store_true",help="skip local Ollama review")
    args=parser.parse_args()
    if not sys.stdin.isatty():
        sys.exit("Run from Terminal.")
    print("WEXP REASON CHECK | No build or flash. Close Web Serial and monitors. The check switches to Wi-Fi mode and returns to HIZ.")
    port=choose_port()
    report=probe(port,args.connect)
    for k,v in report.items():
        print(k+" = "+v)
    if not args.offline:
        athena(report)
    if report["Firmware"] not in TARGETS or report["USB"]!="opened":
        sys.exit("Check USB and version before retrying. No further commands sent.")

if __name__=="__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit("Interrupted.")
