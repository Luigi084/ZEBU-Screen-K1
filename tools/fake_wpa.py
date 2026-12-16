#!/usr/bin/env python3
"""Faux wpa_supplicant (socket de contrôle) pour essayer la page Wi-Fi sur un PC.

    python3 tools/fake_wpa.py /tmp/wpa        puis  "wpa_supplicant": "/tmp/wpa" dans config.json
"""
import os
import socket
import sys

d = sys.argv[1] if len(sys.argv) > 1 else "/tmp/wpa"
os.makedirs(d, exist_ok=True)
path = os.path.join(d, "wlan0")
if os.path.exists(path):
    os.unlink(path)
s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
s.bind(path)
nets = {0: {"ssid": "Maison", "psk": "motdepasse"}, 1: {"ssid": "Atelier", "psk": "x"}}
cur = 0
scan = [("aa:bb:cc:00:00:01", 2437, -48, "[WPA2-PSK-CCMP][ESS]", "Maison"),
        ("aa:bb:cc:00:00:02", 5180, -63, "[WPA2-PSK-CCMP][ESS]", "Atelier"),
        ("aa:bb:cc:00:00:03", 2412, -71, "[WPA2-PSK-CCMP][ESS]", "Livebox-7F21"),
        ("aa:bb:cc:00:00:04", 2462, -80, "[ESS]", "Café du coin"),
        ("aa:bb:cc:00:00:05", 2462, -86, "[WPA2-EAP-CCMP][ESS]", "Entreprise")]
nid = 2


def esc(t):
    return "".join(c if 32 <= ord(c) < 127 else "".join(f"\\x{b:02x}" for b in c.encode()) for c in t)


while True:
    data, addr = s.recvfrom(4096)
    c = data.decode()
    if c == "STATUS":
        r = f"bssid=aa:bb:cc:00:00:01\nssid={esc(nets[cur]['ssid'])}\nid={cur}\nwpa_state=COMPLETED\nip_address=192.168.1.74\n" if cur in nets else "wpa_state=SCANNING\n"
    elif c == "SCAN":
        r = "OK\n"
    elif c == "SCAN_RESULTS":
        r = "bssid / frequency / signal level / flags / ssid\n" + "".join(f"{a}\t{b}\t{x}\t{f}\t{esc(n)}\n" for a, b, x, f, n in scan)
    elif c == "LIST_NETWORKS":
        r = "network id / ssid / bssid / flags\n" + "".join(f"{i}\t{esc(n['ssid'])}\tany\t{'[CURRENT]' if i == cur else ''}\n" for i, n in nets.items())
    elif c == "ADD_NETWORK":
        nets[nid] = {"ssid": "", "psk": ""}
        r = f"{nid}\n"
        nid += 1
    elif c.startswith("SET_NETWORK"):
        _, i, k, v = c.split(" ", 3)
        n = nets[int(i)]
        if k == "ssid":
            n["ssid"] = bytes.fromhex(v).decode() if not v.startswith('"') else v.strip('"')
        elif k == "psk":
            n["psk"] = v.strip('"')
        r = "OK\n"
    elif c.startswith("SELECT_NETWORK"):
        i = int(c.split()[1])
        cur = i if nets.get(i, {}).get("psk") != "faux-mot-de-passe" else -1
        r = "OK\n"
    elif c.startswith("REMOVE_NETWORK"):
        nets.pop(int(c.split()[1]), None)
        r = "OK\n"
    else:
        r = "OK\n"
    print(c, "->", r.splitlines()[0] if r else "")
    s.sendto(r.encode(), addr)
