"""Bitmap font for the Vita UI: the game's VT323 rasterised at the sizes the HUD uses, packed into one atlas.
assets/vt323.fnt: "FNT1", u16 atlasW, u16 atlasH, u8 nSizes, per size: u8 px, u8 lineHeight, u8 ascent, u16 nGlyphs,
per glyph: u16 code, u16 x, u16 y, u8 w, u8 h, i8 xoff, i8 yoff, u8 advance; then atlasW*atlasH alpha bytes."""
import os, struct
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
VT = "/home/claude/closing-time/node_modules/@fontsource/vt323/files/vt323-latin-400-normal.woff2"
SIZES = [22, 30, 46, 18, 60, 80]  # FS_SMALL, FS_MID, FS_BIG, FS_TINY, FS_LARGE, FS_HUGE
CHARS = [chr(c) for c in range(32, 127)] + list("ÉéÀàèÈ·•—–’‘“”…°")
W = 1024

atlas = Image.new("L", (W, 2048), 0)
draw = ImageDraw.Draw(atlas)
x = y = 0
row_h = 0
out_sizes = []
for px in SIZES:
    f = ImageFont.truetype(VT, px)
    asc, desc = f.getmetrics()
    glyphs = []
    for ch in CHARS:
        bbox = f.getbbox(ch)  # (l, t, r, b) relative to the origin at the ascender top
        adv = int(round(f.getlength(ch)))
        if bbox is None or bbox[2] <= bbox[0]:
            glyphs.append((ord(ch), 0, 0, 0, 0, 0, 0, adv)); continue
        gw, gh = bbox[2] - bbox[0], bbox[3] - bbox[1]
        if x + gw + 1 > W: x = 0; y += row_h + 1; row_h = 0
        draw.text((x - bbox[0], y - bbox[1]), ch, font=f, fill=255)
        glyphs.append((ord(ch), x, y, gw, gh, bbox[0], bbox[1], adv))
        x += gw + 1; row_h = max(row_h, gh)
    # glyphs VT323 doesn't have (the browser falls back to a system font for them), drawn: the Vita's face buttons
    # (triangle, square, circle, cross) and the HUD's symbols (filled arrows, the REC dot, heart, note, phone, star)
    ic = int(round(px * 0.58)); lw = max(2, round(px / 10)); top = int(round(asc - px * 0.62))
    SHAPES = ((0x25B3, "tri"), (0x25A1, "sq"), (0x25CB, "ci"), (0xD7, "x"), (0x25B2, "up"), (0x25BC, "down"), (0x25C0, "left"),
              (0x25B6, "right"), (0x25CF, "dot"), (0x2665, "heart"), (0x266A, "note"), (0x260E, "phone"), (0x2605, "star"), (0x2713, "tick"),
              (0x275A, "bar"))
    for code, shape in SHAPES:
        if x + ic + 1 > W: x = 0; y += row_h + 1; row_h = 0
        b = (x, y, x + ic - 1, y + ic - 1)
        e = ic - 1
        if shape == "tri": draw.polygon([(x + ic / 2 - 0.5, y), (x + e, y + e), (x, y + e)], outline=255, width=lw)
        elif shape == "sq": draw.rectangle(b, outline=255, width=lw)
        elif shape == "ci": draw.ellipse(b, outline=255, width=lw)
        elif shape == "x": draw.line([(x, y), (x + e, y + e)], fill=255, width=lw); draw.line([(x + e, y), (x, y + e)], fill=255, width=lw)
        elif shape == "up": draw.polygon([(x + e / 2, y + e * 0.1), (x + e, y + e * 0.9), (x, y + e * 0.9)], fill=255)
        elif shape == "down": draw.polygon([(x, y + e * 0.1), (x + e, y + e * 0.1), (x + e / 2, y + e * 0.9)], fill=255)
        elif shape == "left": draw.polygon([(x + e * 0.1, y + e / 2), (x + e * 0.9, y), (x + e * 0.9, y + e)], fill=255)
        elif shape == "right": draw.polygon([(x + e * 0.1, y), (x + e * 0.9, y + e / 2), (x + e * 0.1, y + e)], fill=255)
        elif shape == "dot": draw.ellipse((x + e * 0.15, y + e * 0.15, x + e * 0.85, y + e * 0.85), fill=255)
        elif shape == "heart":
            r = e / 4
            draw.ellipse((x, y + e * 0.08, x + 2 * r + 1, y + e * 0.08 + 2 * r + 1), fill=255)
            draw.ellipse((x + e - 2 * r - 1, y + e * 0.08, x + e, y + e * 0.08 + 2 * r + 1), fill=255)
            draw.polygon([(x, y + e * 0.08 + r + 1), (x + e, y + e * 0.08 + r + 1), (x + e / 2, y + e)], fill=255)
        elif shape == "note":
            draw.ellipse((x, y + e * 0.62, x + e * 0.5, y + e), fill=255)
            draw.rectangle((x + e * 0.38, y, x + e * 0.38 + lw - 1, y + e * 0.85), fill=255)
            draw.polygon([(x + e * 0.38, y), (x + e * 0.95, y + e * 0.22), (x + e * 0.95, y + e * 0.42), (x + e * 0.38, y + e * 0.2)], fill=255)
        elif shape == "phone":
            draw.rectangle((x, y + e * 0.08, x + e, y + e * 0.3), fill=255)
            draw.rectangle((x, y + e * 0.08, x + e * 0.22, y + e * 0.45), fill=255)
            draw.rectangle((x + e * 0.78, y + e * 0.08, x + e, y + e * 0.45), fill=255)
            draw.polygon([(x + e * 0.2, y + e * 0.42), (x + e * 0.8, y + e * 0.42), (x + e, y + e), (x, y + e)], fill=255)
            draw.ellipse((x + e * 0.36, y + e * 0.55, x + e * 0.64, y + e * 0.83), fill=0)
        elif shape == "star":
            import math
            pts = [(x + e / 2 + math.sin(i * math.pi / 5) * (e / 2 if i % 2 == 0 else e / 5), y + e / 2 - math.cos(i * math.pi / 5) * (e / 2 if i % 2 == 0 else e / 5)) for i in range(10)]
            draw.polygon(pts, fill=255)
        elif shape == "tick": draw.line([(x, y + e * 0.55), (x + e * 0.38, y + e), (x + e, y)], fill=255, width=lw)
        elif shape == "bar": draw.rectangle((x + e * 0.25, y, x + e * 0.75, y + e), fill=255)
        glyphs.append((code, x, y, ic, ic, 1, top, ic + max(2, px // 6)))
        x += ic + 1; row_h = max(row_h, ic)
    out_sizes.append((px, asc + desc, asc, glyphs))
    x = 0; y += row_h + 2; row_h = 0
H = 1
while H < y + 1: H *= 2
atlas = atlas.crop((0, 0, W, H))
# VT323 is a pixel font: keep the edges hard
atlas = atlas.point(lambda v: 255 if v >= 110 else 0)
# a solid 4x4 block in the corner for filled rectangles (UV of its middle)
ImageDraw.Draw(atlas).rectangle((W - 4, H - 4, W - 1, H - 1), fill=255)
buf = bytearray(b"FNT1") + struct.pack("<HHB", W, H, len(out_sizes))
for px, lh, asc, glyphs in out_sizes:
    buf += struct.pack("<BBBH", px, lh, asc, len(glyphs))
    for g in glyphs: buf += struct.pack("<HHHBBbbB", *g)
buf += atlas.tobytes()
os.makedirs(os.path.join(ROOT, "assets"), exist_ok=True)
open(os.path.join(ROOT, "assets", "vt323.fnt"), "wb").write(buf)
atlas.save("/tmp/vt323_atlas.png")
print("font atlas", W, "x", H, "sizes", SIZES, len(buf), "bytes")
