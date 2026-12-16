"""Caméra simulée : flux MJPEG et image seule, comme Crowsnest."""
import io
import math
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from PIL import Image, ImageDraw, ImageFilter


def scenes(part, tint, n=16, size=(1280, 720)):
    """L'intérieur d'une imprimante : plateau, pièce, buse qui se promène."""
    w, h = size
    base = Image.new("RGB", size, (20, 22, 26))
    d = ImageDraw.Draw(base)
    d.polygon([(0, 0), (w, 0), (w - 190, 130), (190, 130)], fill=(30, 33, 38))
    d.rectangle((190, 130, w - 190, 470), fill=(38, 42, 48))
    d.polygon([(0, 0), (190, 130), (190, 470), (0, 700)], fill=(27, 30, 35))
    d.polygon([(w, 0), (w - 190, 130), (w - 190, 470), (w, 700)], fill=(25, 28, 32))
    for x in (190, w - 190):
        d.line((x, 130, x, 470), fill=(58, 63, 70), width=5)
    glow = Image.new("RGB", size, (0, 0, 0))
    ImageDraw.Draw(glow).ellipse((w * 0.2, -160, w * 0.8, 260), fill=tint)
    base = Image.blend(base, Image.composite(glow, base, Image.new("L", size, 120)).filter(ImageFilter.GaussianBlur(90)), 0.5)
    d = ImageDraw.Draw(base)
    bed = [(250, 480), (w - 250, 480), (w - 90, 665), (90, 665)]
    d.polygon(bed, fill=(64, 58, 50))
    d.polygon([bed[3], bed[2], (w - 94, 690), (94, 690)], fill=(34, 32, 30))
    for k in range(1, 10):
        a, b = k / 10, 1 - k / 10
        d.line((bed[0][0] * b + bed[1][0] * a, 480, bed[3][0] * b + bed[2][0] * a, 665), fill=(76, 70, 61), width=2)
        y = 480 + 185 * a ** 1.3
        d.line((250 - 160 * a ** 1.3, y, w - 250 + 160 * a ** 1.3, y), fill=(76, 70, 61), width=2)
    img = Image.open(io.BytesIO(part)).convert("RGBA").resize((430, 430), Image.LANCZOS)
    img = img.crop((0, 215, 430, 430))          # pièce à moitié imprimée
    base.paste(img, (w // 2 - 215, 400), img)
    out = []
    for i in range(n):
        f = base.copy()
        d = ImageDraw.Draw(f)
        x, y = w / 2 + 105 * math.cos(2 * math.pi * i / n), 392 + 22 * math.sin(2 * math.pi * i / n)
        d.rectangle((60, y - 152, w - 60, y - 128), fill=(92, 98, 106))
        d.rectangle((60, y - 152, w - 60, y - 147), fill=(150, 157, 166))
        d.rounded_rectangle((x - 78, y - 205, x + 78, y - 45), 14, fill=(46, 50, 57), outline=(74, 80, 88), width=3)
        d.ellipse((x - 42, y - 178, x + 42, y - 94), fill=(24, 26, 30), outline=(88, 95, 104), width=3)
        for k in range(7):
            a = 2 * math.pi * k / 7 + i * 1.1
            d.line((x, y - 136, x + 36 * math.cos(a), y - 136 + 36 * math.sin(a)), fill=(66, 72, 80), width=8)
        d.polygon([(x - 26, y - 45), (x + 26, y - 45), (x + 20, y - 20), (x + 6, y), (x - 6, y), (x - 20, y - 20)], fill=(196, 158, 84))
        b = io.BytesIO()
        f.filter(ImageFilter.GaussianBlur(0.8)).save(b, "JPEG", quality=82)
        out.append(b.getvalue())
    return out


class Cameras:
    """/cam1/stream, /cam1/snapshot… /video répond comme une caméra WebRTC (page illisible pour l'écran)."""

    def __init__(self, port, part):
        self.port, self.part, self.frames = port, part, {}
        self.hits, self.open, self.fail = [], 0, False
        self.lock = threading.Lock()
        outer = self

        class H(BaseHTTPRequestHandler):
            def log_message(self, *_a):
                pass

            def do_GET(self):
                outer.hits.append(self.path)
                if outer.fail:
                    self.send_error(503)
                elif self.path.startswith("/video"):
                    self.reply("text/html", b"<html></html>")
                elif "snapshot" in self.path:
                    fr = outer.get(self.path)
                    self.reply("image/jpeg", fr[int(time.time() * 4) % len(fr)])
                else:
                    self.stream(outer.get(self.path), "nolength" in self.path)

            def reply(self, kind, b):
                self.send_response(200)
                self.send_header("Content-Type", kind)
                self.send_header("Content-Length", str(len(b)))
                self.end_headers()
                self.wfile.write(b)

            def stream(self, fr, bare):
                self.send_response(200)
                self.send_header("Content-Type", "multipart/x-mixed-replace;boundary=coupure")
                self.end_headers()
                outer.open += 1
                i = 0
                try:
                    while not outer.fail:
                        b = fr[i % len(fr)]
                        i += 1
                        n = b"" if bare else b"Content-Length: %d\r\n" % len(b)
                        self.wfile.write(b"--coupure\r\nContent-Type: image/jpeg\r\n" + n + b"\r\n" + b + b"\r\n")
                        time.sleep(1 / 15)
                except OSError:
                    pass
                finally:
                    outer.open -= 1

        self.srv = ThreadingHTTPServer(("0.0.0.0", port), H)
        self.srv.daemon_threads = True
        threading.Thread(target=self.srv.serve_forever, daemon=True).start()

    def get(self, path):
        k = 2 if "cam2" in path else 1
        with self.lock:
            if k not in self.frames:
                self.frames[k] = scenes(self.part, (255, 214, 160) if k == 1 else (120, 180, 255))
        return self.frames[k]

    def listing(self, mode):
        u = f"http://localhost:{self.port}"

        def cam(name, service, stream, snap, **kw):
            return {"name": name, "enabled": True, "service": service, "stream_url": stream, "snapshot_url": snap, "target_fps": 15,
                    "flip_horizontal": False, "flip_vertical": False, "rotation": 0, "aspect_ratio": "16:9", **kw}
        one = cam("Chambre", "mjpegstreamer-adaptive", u + "/cam1/stream", u + "/cam1/snapshot")
        return {"one": [one],
                "two": [one, cam("Buse", "mjpegstreamer", u + "/cam2/stream?nolength", "", rotation=90)],
                "webrtc": [cam("Chambre", "webrtc-mediamtx", u + "/video", u + "/cam1/snapshot")],
                "video": [cam("Chambre", "webrtc-mediamtx", u + "/video", "")],
                "off": [dict(one, enabled=False)],
                "none": []}[mode]
