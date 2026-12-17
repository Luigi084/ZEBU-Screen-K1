#!/usr/bin/env python3
"""Fausse imprimante Moonraker pour essayer l'interface sans machine.

    pip install websockets pillow
    python3 tools/sim_moonraker.py [--port 7125] [--state printing|paused|complete|standby|shutdown] [--at 0.37]
"""
import argparse
import asyncio
import io
import json
import math
import re
import time

from PIL import Image, ImageDraw
from websockets.asyncio.server import serve
from websockets.datastructures import Headers
from websockets.http11 import Response

from sim_camera import Cameras


def part_png(size, col, sides, twist, prof):
    """Petit rendu ombré d'un vase, tranche par tranche, sur fond transparent."""
    S = size * 2
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    n, h = 170, 0.74
    for i in range(n):
        z = i / (n - 1)
        r = prof(z) * S * 0.36
        cx, cy = S / 2, S * (0.87 - z * h)
        pts = []
        for k in range(120):
            a = 2 * math.pi * k / 120
            rr = r * (1 + 0.085 * math.cos(sides * (a + twist * z)))
            pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a) * 0.34, a, rr))
        for k in range(60):                      # moitié visible
            x1, y1, a, _ = pts[k]
            x2, y2, _, _ = pts[k + 1]
            slope = -math.sin(sides * (a + twist * z))
            light = 0.50 + 0.30 * math.cos(a - 2.2) + 0.24 * slope + (0.05 if i % 6 < 3 else 0)
            light = max(0.16, min(1.12, light))
            d.line((x1, y1, x2, y2), fill=tuple(min(255, int(c * light)) for c in col) + (255,), width=6)
        if i == n - 1:
            d.polygon([p[:2] for p in pts], fill=tuple(int(c * 0.42) for c in col) + (255,))
            d.line([p[:2] for p in pts] + [pts[0][:2]], fill=tuple(min(255, int(c * 1.1)) for c in col) + (255,), width=5)
    im = im.resize((size, size), Image.LANCZOS)
    b = io.BytesIO()
    im.save(b, "PNG")
    return b.getvalue()


FILES = {
    "Vase_torsade_PETG_0.2.gcode": ((238, 120, 52), 7, 1.5, lambda z: 0.62 + 0.36 * math.sin(0.5 + 3.4 * z) ** 2, 14820, 96, "PETG"),
    "Engrenage_conique_x4.gcode": ((90, 170, 220), 14, 0.5, lambda z: 1.0 - 0.45 * z, 5460, 41, "ABS"),
    "Lampe_de_chevet.gcode": ((235, 228, 210), 10, -0.9, lambda z: 0.55 + 0.45 * math.sin(math.pi * (0.15 + 0.8 * z)), 31200, 212, "PLA"),
    "Pied_enceinte_gauche.gcode": ((120, 126, 130), 4, 0.0, lambda z: 1.0 - 0.3 * z + 0.15 * z * z, 9900, 74, "ABS-CF"),
    "Bouton_volume.gcode": ((205, 60, 60), 24, 0.0, lambda z: 0.9 if z < 0.75 else 0.9 - (z - 0.75), 1320, 8, "PETG"),
}
HEATERS = {"extruder": [24, 0, 310], "heater_bed": [23, 0, 120], "heater_generic chambre": [26, 0, 70]}
SENSORS = {"temperature_sensor EBB36": 41.0, "temperature_sensor hote": 47.0}
MACROS = {"PRINT_START": "Prépare l'impression", "PRINT_END": "", "CHANGER_PEI": "Recalibre la sonde après un changement de plaque",
          "CHARGER_FILAMENT": "Chauffe et charge le filament", "RETIRER_FILAMENT": "", "PURGE_LIGNE": "", "TAP_Z": "",
          "SCAN_PLATEAU": "Relève le maillage du plateau", "_INTERNE": ""}


WEB = ""
BARE = False
BODY = {}
REAL = {"CHANGEMENT_PEI": "\nRESPOND TYPE=command MSG=\"action:prompt_begin Changement de PEI\"",
        "PREHEAT_PLA": "\nM140 S55\nM104 S100\nled_on", "PREHEAT_PETG": "\nM140 S70\nM104 S100\nled_on",
        "PREHEAT_ABS": "\nM140 S98\nM104 S100\nSET_HEATER_TEMPERATURE HEATER=chambre TARGET=45\nled_on",
        "LOAD_FILAMENT": "\n_LED_CHARGE\nM109 S230\nM83\nG1 E65 F700\nM109 S0\nM106 S255",
        "UNLOAD_FILAMENT": "\n M109 S230\nM83\nG1 E-150 F700\nM109 S0"}


def bed(seed, n=7):
    """Relief plausible : pente, creux central et un peu de bruit."""
    out = []
    for r in range(n):
        y = 2 * r / (n - 1) - 1
        out.append([round(0.055 * (2 * c / (n - 1) - 1) - 0.03 * y - 0.075 * math.exp(-2.2 * ((2 * c / (n - 1) - 1) ** 2 + y * y))
                          + 0.05 * (2 * c / (n - 1) - 1) * y + 0.012 * math.sin(seed + 5 * r + 3 * c), 4) for c in range(n)])
    return out


def smooth(m, k=3):
    """Maillage resserré (interpolation simple), comme mesh_matrix."""
    n, out = len(m), []
    for i in range((n - 1) * k + 1):
        r, fr = min(i // k, n - 2), i / k - min(i // k, n - 2)
        out.append([])
        for j in range((n - 1) * k + 1):
            c, fc = min(j // k, n - 2), j / k - min(j // k, n - 2)
            out[-1].append(round((m[r][c] * (1 - fc) + m[r][c + 1] * fc) * (1 - fr) + (m[r + 1][c] * (1 - fc) + m[r + 1][c + 1] * fc) * fr, 5))
    return out


SHAPERS = {"x": ("mzv", [("zv", 57.8, 14.8, 0.054, 12300), ("mzv", 52.4, 1.6, 0.079, 8400), ("ei", 66.0, 1.1, 0.093, 7100),
                         ("2hump_ei", 82.2, 0.0, 0.100, 6600), ("3hump_ei", 98.4, 0.0, 0.112, 5900)]),
           "y": ("ei", [("zv", 41.0, 21.5, 0.096, 6100), ("mzv", 38.2, 6.4, 0.148, 4400), ("ei", 48.6, 2.3, 0.171, 3900),
                        ("2hump_ei", 60.4, 0.3, 0.186, 3500), ("3hump_ei", 72.6, 0.0, 0.205, 3200)])}


class Sim:
    def __init__(self, a):
        self.clients, self.subs = set(), {}
        self.state, self.prog, self.file = "standby", 0.0, ""
        self.msg, self.klippy = "", "ready"
        self.speed, self.flow, self.fan, self.z, self.homed = 1.0, 1.0, 0.0, 0.0, ""
        self.pos, self.abs = [0.0, 0.0, 0.0], True
        self.hist = []
        self.profiles, self.mesh, self.pending = {"default": bed(1), "chaud_70": bed(4)}, "default", False
        if a.state == "shutdown":
            self.emergency()
        elif a.state != "standby":
            self.start(list(FILES)[0])
            self.state, self.prog = a.state, 1.0 if a.state == "complete" else a.at
            for k, t in (("extruder", 230), ("heater_bed", 70), ("heater_generic chambre", 45)):
                HEATERS[k][0] = HEATERS[k][1] = t
            if a.state == "complete":
                for h in HEATERS.values():
                    h[1] = 0
            self.fan = 0.6
        self.thumbs = {}
        for n, (c, s, t, p, *_r) in FILES.items():
            self.thumbs[n] = part_png(400, c, s, t, p)
        self.cams, self.cam = a.cam, Cameras(a.port + 100, self.thumbs[list(FILES)[0]])
        # CFS de Creality (objet « box ») : A décrite par RFID, B décrite, C sans étiquette, D vide
        self.cfs = a.cfs
        self.ev = 0.0
        self.led = None if a.no_led else 0.0    # K1 : [output_pin LED], sans macro de lumière
        self.box = {"vender": ["Creality", "Creality", "-1", "-1"], "material_type": ["101001", "104001", "-1", "-1"],
                    "color_value": ["0E14E2C", "0F2F2F2", "0F5A623", "-1"], "remain_len": ["212", "86", "-1", "-1"]}
        self.t_cmd = "T1A" if a.state != "standby" else ""

    def emergency(self):
        self.klippy, self.msg = "shutdown", "Arrêt d'urgence demandé.\nUtilisez FIRMWARE_RESTART pour repartir."

    def start(self, f):
        self.file, self.prog, self.state, self.homed = f, 0.0, "printing", "xyz"

    def meta(self, f):
        _c, _s, _t, _p, sec, g, mat = FILES[f]
        return {"filename": f, "size": 9000000, "modified": time.time() - list(FILES).index(f) * 86000, "estimated_time": sec,
                "filament_weight_total": g, "filament_type": mat, "layer_height": 0.2, "first_layer_height": 0.2, "layer_count": 620,
                "object_height": 124, "gcode_start_byte": 1000, "gcode_end_byte": 8999000,
                "thumbnails": [{"width": 400, "height": 400, "size": 1, "relative_path": f".thumbs/{f}.png"}]}

    def status(self):
        pr = FILES[self.file][4] if self.file else 0
        st = {
            "webhooks": {"state": self.klippy, "state_message": self.msg},
            "print_stats": {"filename": self.file, "state": self.state, "print_duration": pr * self.prog, "total_duration": pr * self.prog + 260,
                            "message": "", "info": {"total_layer": 620 if self.file else None, "current_layer": int(self.prog * 620) if self.file else None}},
            "virtual_sdcard": {"progress": self.prog, "file_position": int(1000 + self.prog * 8998000)},
            "gcode_move": {"speed_factor": self.speed, "extrude_factor": self.flow, "homing_origin": [0, 0, self.z, 0],
                           "gcode_position": self.pos + [0]},
            "toolhead": {"homed_axes": self.homed}, "fan": {"speed": self.fan}, "idle_timeout": {"state": "Ready"},
            "configfile": {"save_config_pending": self.pending},
            "bed_mesh": {"profile_name": "", "mesh_min": [0, 0], "mesh_max": [0, 0], "probed_matrix": [[]], "mesh_matrix": [[]],
                         "profiles": {k: {} for k in self.profiles}},
        }
        if self.mesh:
            m = self.profiles[self.mesh]
            st["bed_mesh"].update(profile_name=self.mesh, mesh_min=[10, 10], mesh_max=[195, 180], probed_matrix=m, mesh_matrix=smooth(m))
        for k, (t, tg, _m) in HEATERS.items():
            st[k] = {"temperature": round(t, 2), "target": tg, "power": 0.4 if tg else 0}
        st["extruder"]["can_extrude"] = HEATERS["extruder"][0] > 170
        for k, t in SENSORS.items():
            st[k] = {"temperature": t}
        st["motion_report"] = {"live_extruder_velocity": self.ev}
        if self.led is not None:
            st["output_pin LED"] = {"value": self.led}
        if self.cfs:
            off = {"state": "None", "version": "-1"}
            st["box"] = {"state": "connect", "t_command": self.t_cmd,
                         "T1": {"state": "connect", "version": "1.1.3", **self.box}, "T2": off, "T3": off, "T4": off}
        return st

    async def send(self, method, params):
        m = json.dumps({"jsonrpc": "2.0", "method": method, "params": params})
        for c in list(self.clients):
            try:
                await c.send(m)
            except Exception:
                self.clients.discard(c)

    async def say(self, txt):
        await self.send("notify_gcode_response", [txt])

    async def gcode(self, script):
        rel = False
        for line in script.splitlines():
            self.hist.append(line)
            w = line.split()
            if not w:
                continue
            c, kv = w[0].upper(), dict(x.split("=", 1) for x in w[1:] if "=" in x)
            num = {x[0].upper(): float(x[1:]) for x in w[1:] if re.fullmatch(r"[A-Za-z]-?[\d.]+", x)}
            if c == "TOGGLE_LED" and self.led is not None:
                self.led = 0.3 if self.led < 0.15 else 0.0
            elif c == "SET_PIN" and kv.get("PIN") == "LED" and self.led is not None:
                self.led = max(0.0, min(1.0, float(kv.get("VALUE", 0))))
            elif self.cfs and re.fullmatch(r"T[0-3]", c):
                await asyncio.sleep(1.0)
                self.t_cmd = "T1" + "ABCD"[int(c[1])]
                await self.say(f"// CFS : emplacement {'ABCD'[int(c[1])]} chargé")
            elif self.cfs and c == "BOX_QUIT_MATERIAL":
                await asyncio.sleep(1.0)
                self.t_cmd = ""
                await self.say("// CFS : filament retiré")
            elif self.cfs and c == "BOX_INFO_REFRESH":
                self.box["remain_len"][0] = str(int(self.box["remain_len"][0]) - 1)
            elif c == "SET_HEATER_TEMPERATURE":
                for k, h in HEATERS.items():
                    if k.split()[-1] == kv["HEATER"]:
                        h[1] = float(kv["TARGET"])
            elif c == "TURN_OFF_HEATERS":
                for h in HEATERS.values():
                    h[1] = 0
            elif c == "G28":
                axes = "".join(x.lower() for x in w[1:]) or "xyz"
                await asyncio.sleep(0.6)
                self.homed = "".join(sorted(set(self.homed + axes)))
                for i, a in enumerate("xyz"):
                    if a in axes:
                        self.pos[i] = [205.0, 0.0, 10.0][i]
            elif c == "G91":
                rel = True
            elif c == "G1":
                if "E" in num:
                    if HEATERS["extruder"][0] < 170:
                        raise ValueError("Extrude below minimum temp")
                    if abs(num["E"]) > 50:
                        raise ValueError("Extrude only move too long")
                    self.ev = (1 if num["E"] > 0 else -1) * num["F"] / 60      # mm/s, pour motion_report
                    await asyncio.sleep(abs(num["E"]) / num["F"] * 30)     # moitié du temps réel
                    self.ev = 0.0
                for i, a in enumerate("XYZ"):
                    if a in num:
                        v = self.pos[i] + num[a] if rel else num[a]
                        if not 0 <= v <= [205, 190, 180][i]:
                            await self.say(f"!! Move out of range: {v:.3f}")
                            raise ValueError(f"Move out of range: {v:.3f}")
                        self.pos[i] = v
            elif c == "M84":
                self.homed = ""
            elif c == "M106":
                self.fan = num["S"] / 255
            elif c == "M220":
                self.speed = num["S"] / 100
            elif c == "M221":
                self.flow = num["S"] / 100
            elif c == "SET_GCODE_OFFSET":
                self.z += float(kv["Z_ADJUST"])
            elif c.startswith("BED_MESH") or c == "SHAPER_CALIBRATE":
                await self.calibrate(c, kv, w)
            elif c == "ACCELEROMETER_QUERY":
                await self.say("// accelerometer values (x, y, z): 112.654, 37.211, 9744.903")
            elif c == "SAVE_CONFIG":
                self.pending = False
                await self.rpc("printer.restart", {})
                raise ValueError("Klippy Disconnected")
            elif c == "SDCARD_RESET_FILE":
                self.file, self.state, self.prog = "", "standby", 0.0
            elif c == "CHANGEMENT_PEI":          # textes d'une vraie macro
                for x in ("begin Changement PEI", "text Recalibration de l'Eddy sur la plaque en place.",
                          "text Plateau 98 C, buse 100 C, tete au centre. Duree 10 a 20 min.",
                          "text Verifier : plaque propre et bien a plat, buse sans residu.",
                          "footer_button Annuler|RESPOND TYPE=command MSG=action:prompt_end|secondary",
                          "footer_button Lancer|_PEI_LANCER BED=98.0 BUSE=100.0|primary", "show"):
                    await self.say("// action:prompt_" + x)
            elif c == "CHANGER_PEI":
                for x in ("begin Changement de plaque PEI", "text Posez la nouvelle plaque, buse propre, puis validez. La sonde sera recalibrée.",
                          "footer_button Annuler|RESPOND type=command msg=action:prompt_end|error",
                          "footer_button Plaque en place|SCAN_PLATEAU|primary", "show"):
                    await self.say("// action:prompt_" + x)
            elif c == "SCAN_PLATEAU":
                await self.say("// action:prompt_end")
                await self.say("// Scan du plateau terminé, écart 0.082 mm")
            elif c == "RESPOND":
                await self.say("// action:prompt_end")
            elif c in ("LOAD_FILAMENT", "UNLOAD_FILAMENT"):
                await asyncio.sleep(0.5)
                HEATERS["extruder"][1], self.fan = 0, 1.0
            elif c in MACROS:
                await self.say(f"// {c} terminé")
            elif c not in ("SAVE_GCODE_STATE", "RESTORE_GCODE_STATE", "M83"):
                await self.say(f'// Unknown command:"{c}"')

    async def calibrate(self, c, kv, w):
        if c == "BED_MESH_CLEAR":
            self.mesh = ""
        elif c == "BED_MESH_PROFILE":
            self.mesh = kv["LOAD"].strip('"')
        elif not all(a in self.homed for a in "xyz"):
            raise ValueError("Must home axis first")
        elif c == "BED_MESH_CALIBRATE":
            await asyncio.sleep(1.2)
            self.profiles["default"], self.mesh, self.pending = bed(9), "default", True
            await self.say("// Mesh Bed Leveling Complete")
        else:
            for a in (kv["AXIS"].lower() if "AXIS" in kv else "xy"):
                await self.say(f"// Testing axis {a}")
                for f in range(5, 135, 4):
                    await self.say(f"// Testing frequency {f} Hz")
                    await asyncio.sleep(0.03)
                await self.say("// Wait for calculations..")
                await self.say(f"// Calculating the best input shaper parameters for {a} axis")
                best, rows = SHAPERS[a]
                for n, f, vib, sm, acc in rows:
                    await self.say(f"// Fitted shaper '{n}' frequency = {f:.1f} Hz (vibrations = {vib:.1f}%, smoothing ~= {sm:.3f})")
                    await self.say(f"// To avoid too much smoothing with '{n}', suggested max_accel <= {acc:.0f} mm/sec^2")
                fb = next(r[1] for r in rows if r[0] == best)
                await self.say(f"// Recommended shaper_type_{a} = {best}, shaper_freq_{a} = {fb:.1f} Hz")
                name = f"/tmp/calibration_data_{a}_simulation.csv"
                with open(name, "w", encoding="utf-8") as out:
                    out.write("freq,psd_x,psd_y,psd_z,psd_xyz,shapers:," + ",".join(f"{r[0]}({r[1]:.1f})" for r in rows) + "\n")
                    for i in range(25, 666):
                        f = i * 0.2
                        p = 9e3 / (1 + ((f - fb) / 4.5) ** 2) + 2.2e3 / (1 + ((f - fb * 1.7) / 7) ** 2) + 250 * (1 + math.sin(f / 3))
                        red = [min(1.0, ((f - r[1]) / (14 + 6 * k)) ** 2 + 0.02) for k, r in enumerate(rows)]
                        out.write(f"{f:.1f},{p * .7:.3e},{p * .2:.3e},{p * .1:.3e},{p:.3e},," + ",".join(f"{x:.3f}" for x in red) + "\n")
                await self.say(f"// Shaper calibration data written to {name} file")
            self.pending = True

    async def rpc(self, m, p):
        if m == "server.connection.identify":
            return {"connection_id": 1}
        if m == "sim.history":
            return self.hist
        if m == "sim.cams":                  # change les caméras déclarées, ou les met en panne
            self.cam.fail = bool(p.get("fail"))
            if p.get("mode", self.cams) != self.cams:
                self.cams = p["mode"]
                await self.send("notify_webcams_changed", [{"webcams": self.cam.listing(self.cams)}])
            return {"hits": self.cam.hits, "open": self.cam.open}
        if m == "server.webcams.list":
            return {"webcams": self.cam.listing(self.cams)}
        if m == "server.info":
            return {"klippy_connected": True, "klippy_state": self.klippy}
        if m == "printer.info":
            return {"state": self.klippy, "state_message": self.msg}
        if m == "printer.objects.list":
            return {"objects": list(self.status()) + ["gcode_macro " + x for x in MACROS]}
        if m == "printer.gcode.help":
            h = {"G28": "Home", "SET_HEATER_TEMPERATURE": "Set heater"}
            if self.cfs:
                h.update(BOX_QUIT_MATERIAL="Unload", BOX_INFO_REFRESH="Refresh")
            return h
        if m == "printer.objects.query" and "configfile" not in (p.get("objects") or {}):
            now = self.status()
            return {"status": {k: now[k] for k in (p.get("objects") or {}) if k in now}}
        if m == "printer.objects.query":
            st = {k: {"max_temp": h[2]} for k, h in HEATERS.items()}
            st["extruder"]["max_extrude_only_distance"] = 50.0
            if not BARE:
                st.update({"bed_mesh": {"speed": 200}, "resonance_tester": {"min_freq": 5.0, "max_freq": 133.0}, "adxl345": {},
                           "probe_eddy_current btt_eddy": {}, "input_shaper": {"shaper_type_x": "mzv", "shaper_freq_x": 48.0, "shaper_freq_y": 0.0}})
            if self.led is not None:
                st["output_pin led"] = {"pin": "PB0", "pwm": True, "cycle_time": 0.01, "value": 1.0, "scale": 1.0}
            st.update({"gcode_macro " + k.lower(): {"description": v or "G-Code macro", "gcode": BODY.get(k, "")} for k, v in MACROS.items()})
            return {"status": {"configfile": {"settings": st}}}
        if m == "printer.objects.subscribe":
            return {"status": self.status()}
        if m == "server.database.get_item":
            h = lambda v, on=True: {"value": v, "type": "heater", "active": on, "bool": on}
            if p["namespace"] == WEB == "fluidd" and p["key"] == "uiSettings.dashboard.tempPresets":
                return {"value": [{"id": "a", "name": "PETG maison", "gcode": "M106 S0",
                                   "values": {"extruder": h(190), "heater_bed": h(70), "chambre": h(50, False)}},
                                  {"id": "b", "name": "ABS", "values": {"extruder": h(240), "heater_bed": h(98)}}]}
            if p["namespace"] == WEB == "mainsail" and p["key"] == "presets.presets":
                return {"value": {"u1": {"name": "ASA", "gcode": "",
                                         "values": {"extruder": h("250"), "heater_generic chambre": h(55)}}}}
            raise ValueError("Key not found")
        if m == "server.temperature_store":
            out = {}
            for k, h in HEATERS.items():
                goal = h[1] or h[0]
                ts = [goal if not h[1] else 23 + (goal - 23) * (1 - math.exp(-i / 50)) for i in range(300)]
                out[k] = {"temperatures": [t + 0.3 * math.sin(i / 4) for i, t in enumerate(ts)], "targets": [h[1]] * 300}
            return out
        if m == "printer.gcode.script":
            await self.gcode(p["script"])
        elif m == "printer.print.start":
            self.start(p["filename"])
        elif m == "printer.print.pause":
            self.state = "paused"
        elif m == "printer.print.resume":
            self.state = "printing"
        elif m == "printer.print.cancel":
            self.state = "cancelled"
        elif m == "printer.emergency_stop":
            self.emergency()
            await self.send("notify_klippy_shutdown", [])
        elif m in ("printer.restart", "printer.firmware_restart"):
            async def boot():
                self.klippy, self.msg, self.state, self.file, self.homed = "disconnected", "", "standby", "", ""
                await self.send("notify_klippy_disconnected", [])
                await asyncio.sleep(1.5)
                self.klippy, self.msg = "startup", "Printer is not ready"
                await asyncio.sleep(1.5)
                self.klippy, self.msg = "ready", ""
                await self.send("notify_klippy_ready", [])
            self.boot = asyncio.create_task(boot())
        elif m == "server.files.metadata":
            return self.meta(p["filename"])
        elif m == "server.files.get_directory":
            if p["path"] != "gcodes":
                return {"dirs": [], "files": []}
            return {"dirs": [{"dirname": "Prototypes"}, {"dirname": ".thumbs"}], "files": [self.meta(f) for f in FILES]}
        return "ok"

    async def client(self, ws):
        self.clients.add(ws)
        try:
            # comme Klipper : le G-code s'exécute à la suite, mais les questions ont leur réponse pendant ce temps
            lock, tasks = asyncio.Lock(), set()

            async def answer(q):
                try:
                    r = {"result": await self.rpc(q["method"], q.get("params") or {})}
                except Exception as e:
                    r = {"error": {"code": 400, "message": str(e)}}
                await ws.send(json.dumps({"jsonrpc": "2.0", "id": q["id"], **r}))

            async def script(q):
                async with lock:
                    await answer(q)
            async for raw in ws:
                q = json.loads(raw)
                if q["method"] == "printer.gcode.script":
                    t = asyncio.create_task(script(q))
                    tasks.add(t)
                    t.add_done_callback(tasks.discard)
                else:
                    await answer(q)
        finally:
            self.clients.discard(ws)

    def http(self, _conn, req):
        m = re.search(r"/\.thumbs/(.+)\.png$", req.path)
        if m and m.group(1) in self.thumbs:
            b = self.thumbs[m.group(1)]
            return Response(200, "OK", Headers({"Content-Type": "image/png", "Content-Length": str(len(b)), "Connection": "close"}), b)
        return None

    async def run(self):
        n = 0
        while True:
            await asyncio.sleep(0.25)
            n += 1
            for k, h in HEATERS.items():
                goal, rate = (h[1], 0.06) if h[1] else (23, 0.004)
                h[0] += (goal - h[0]) * rate + 0.12 * math.sin(n / 3 + len(k))
            if self.state == "printing" and self.klippy == "ready":
                self.prog = min(1.0, self.prog + 0.25 * self.speed / FILES[self.file][4])
                self.pos = [100 + 40 * math.sin(n / 5), 95 + 40 * math.cos(n / 5), self.prog * 124]
                if self.prog >= 1:
                    self.state = "complete"
            if self.klippy == "ready":
                await self.send("notify_status_update", [self.status(), time.time()])


async def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=7125)
    ap.add_argument("--state", default="standby")
    ap.add_argument("--no-filament-macros", action="store_true")
    ap.add_argument("--real-macros", action="store_true", help="macros PREHEAT_* et LOAD_FILAMENT complètes")
    ap.add_argument("--bare", action="store_true", help="sans maillage ni accéléromètre")
    ap.add_argument("--cam", default="one", help="caméras : one, two, webrtc, video, off ou none")
    ap.add_argument("--web", default="", help="préréglages : fluidd ou mainsail")
    ap.add_argument("--at", type=float, default=0.37)
    ap.add_argument("--cfs", action="store_true", help="CFS de Creality branché (objet box)")
    ap.add_argument("--no-led", action="store_true", help="sans [output_pin LED] (lumière des K1)")
    ap.add_argument("--light-macro", action="store_true", help="macro TOGGLE_LED qui pilote output_pin LED")
    a = ap.parse_args()
    if a.light_macro:
        MACROS["TOGGLE_LED"] = "Lumiere"
        BODY["TOGGLE_LED"] = "\n{% set v = printer['output_pin LED'].value %}\n{% if v < 0.15 %}\n  SET_PIN PIN=LED VALUE=0.3\n{% else %}\n  SET_PIN PIN=LED VALUE=0\n{% endif %}"
    global WEB, BARE
    WEB, BARE = a.web, a.bare
    if a.real_macros:
        MACROS.update({k: "" for k in REAL})
        BODY.update(REAL)
    if a.no_filament_macros:
        del MACROS["CHARGER_FILAMENT"], MACROS["RETIRER_FILAMENT"]
    sim = Sim(a)
    async with serve(sim.client, "0.0.0.0", a.port, process_request=sim.http):
        print(f"Fausse imprimante sur ws://127.0.0.1:{a.port}", flush=True)
        await sim.run()


if __name__ == "__main__":
    asyncio.run(main())
