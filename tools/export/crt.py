"""The office CRTs' little pictures, drawn by the browser game's own canvas code, for the port to compose live:
the café logo the screensaver bounces around (office/textures.ts logo(), at its size 26) and the text the camera
monitor shows ("CAM SYS", "STANDBY" and each night's line from office/nightPosters.ts CRT_LINES, bold 9px monospace).
usage: python3 crt.py   (game 1's dev server on :4174) -> assets/crt.bin
crt.bin: "CRT1", logo: u16 w, u16 h, u16 ox, u16 oy, w*h RGBA; u16 nStrings, per string: u8 len + utf8, u16 w, u16 h,
w*h coverage bytes (the text's top-left at y = 0, as textBaseline "top" puts it)."""
import base64, json, os, struct
from playwright.sync_api import sync_playwright

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
URL = "http://127.0.0.1:4174/"

JS = """async () => {
  const T = await import('/src/office/textures.ts');
  const N = await import('/src/office/nightPosters.ts');
  const b64 = (u8) => { let s = ''; for (let i = 0; i < u8.length; i += 0x8000) s += String.fromCharCode.apply(null, u8.subarray(i, i + 0x8000)); return btoa(s); };
  const c = document.createElement('canvas'); c.width = 64; c.height = 48;
  const g = c.getContext('2d');
  g.clearRect(0, 0, 64, 48);
  T.logo(g, 24, 24, 26);
  const logo = b64(new Uint8Array(g.getImageData(0, 0, 64, 48).data.buffer));
  const strings = ['CAM SYS', 'STANDBY'];
  for (const l of N.CRT_LINES) for (const p of l.split('|')) if (!strings.includes(p)) strings.push(p);
  const out = [];
  for (const s of strings) {
    const w = 64, h = 14;
    const cc = document.createElement('canvas'); cc.width = w; cc.height = h;
    const x = cc.getContext('2d');
    x.font = 'bold 9px monospace'; x.textAlign = 'left'; x.textBaseline = 'top'; x.fillStyle = '#fff';
    x.fillText(s, 0, 0);
    const tw = Math.ceil(x.measureText(s).width);
    const px = x.getImageData(0, 0, w, h).data, cov = new Uint8Array(tw * h);
    for (let yy = 0; yy < h; yy++) for (let xx = 0; xx < tw; xx++) cov[yy * tw + xx] = px[(yy * w + xx) * 4 + 3];
    out.push({ s, w: tw, h, cov: b64(cov) });
  }
  return { logo, strings: out, lines: N.CRT_LINES };
}"""

with sync_playwright() as p:
    b = p.chromium.launch(executable_path="/usr/bin/google-chrome", headless=True, args=["--use-angle=swiftshader", "--enable-unsafe-swiftshader"])
    pg = b.new_page(viewport={"width": 640, "height": 480})
    pg.goto(URL + "?nosplash")
    pg.wait_for_function("!!window.closingTime", timeout=240000)
    d = pg.evaluate(JS)
    b.close()

buf = bytearray(b"CRT1") + struct.pack("<HHHH", 64, 48, 24, 24) + base64.b64decode(d["logo"])
buf += struct.pack("<H", len(d["strings"]))
for st in d["strings"]:
    e = st["s"].encode()
    buf += struct.pack("<B", len(e)) + e + struct.pack("<HH", st["w"], st["h"]) + base64.b64decode(st["cov"])
os.makedirs(os.path.join(ROOT, "assets"), exist_ok=True)
open(os.path.join(ROOT, "assets", "crt.bin"), "wb").write(buf)
print("crt.bin", len(buf), "bytes;", len(d["strings"]), "strings; lines", d["lines"])
