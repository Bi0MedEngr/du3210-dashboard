#!/usr/bin/env python3
"""Write a wpa_supplicant.conf from an Arduino-style wifi_secrets.h: WIFI_SSID /
WIFI_PASS (home) and, when present, WIFI_SSID2 / WIFI_PASS2 (work), the same
file and rule as the ring meter: whichever is in range is used, home wins if
both are. Prints nothing secret.
Usage: make_wpa.py wifi_secrets.h OUT.conf"""
import re, sys
src, out = sys.argv[1], sys.argv[2]
h = open(src).read()
def get(k, need=True):
    m = re.search(r'#define\s+%s\s+"((?:[^"\\]|\\.)*)"' % k, h)
    if not m:
        if need: sys.exit(f"{k} not found in {src}")
        return None
    return m.group(1).encode().decode("unicode_escape")
nets = [(get("WIFI_SSID"), get("WIFI_PASS"), 2)]
if get("WIFI_SSID2", False):
    nets.append((get("WIFI_SSID2"), get("WIFI_PASS2", False) or "", 1))
q = lambda s: '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'
with open(out, "w") as f:
    f.write("ctrl_interface=/var/run/wpa_supplicant\nupdate_config=0\n")
    for ssid, psk, prio in nets:
        f.write("\nnetwork={\n")
        f.write(f"\tssid={q(ssid)}\n")
        f.write(f"\tpsk={q(psk)}\n" if psk else "\tkey_mgmt=NONE\n")
        f.write(f"\tscan_ssid=1\n\tpriority={prio}\n}}\n")
print(f"wrote {out}: " + ", ".join(f"ssid length {len(s)} psk {'set' if p else 'open'} priority {r}" for s, p, r in nets))
