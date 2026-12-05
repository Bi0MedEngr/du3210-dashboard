#!/usr/bin/env python3
"""Write a wpa_supplicant.conf for the home network from an Arduino-style
wifi_secrets.h (WIFI_SSID / WIFI_PASS). Prints nothing secret.
Usage: make_wpa.py wifi_secrets.h OUT.conf"""
import re, sys
src, out = sys.argv[1], sys.argv[2]
h = open(src).read()
def get(k):
    m = re.search(r'#define\s+%s\s+"((?:[^"\\]|\\.)*)"' % k, h)
    if not m: sys.exit(f"{k} not found in {src}")
    return m.group(1).encode().decode("unicode_escape")
ssid, psk = get("WIFI_SSID"), get("WIFI_PASS")
q = lambda s: '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'
with open(out, "w") as f:
    f.write("ctrl_interface=/var/run/wpa_supplicant\nupdate_config=0\n\nnetwork={\n")
    f.write(f"\tssid={q(ssid)}\n")
    f.write(f"\tpsk={q(psk)}\n" if psk else "\tkey_mgmt=NONE\n")
    f.write("\tscan_ssid=1\n}\n")
print(f"wrote {out} (ssid length {len(ssid)}, psk {'set' if psk else 'open network'})")
