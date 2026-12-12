"""Draws assets/controls.png (960x544, transparent): the PS Vita with a label and a line for every control the game
uses, for the start-up screens and How to Play. The game draws the page's title and hint over it.

The Vita is the PlayStation Vita illustration by Tokyoship (Wikimedia Commons, CC BY 3.0) with Sony's logos removed
(vita_front_nologos.png); the office in its screen is the game's own screenshot.
usage: python3 tools/controls/make_controls.py   (from the repository root)"""
import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
W, H = 960, 544
CREAM, PINK, GOLD, GREY, LINE = (232, 226, 208), (244, 166, 187), (201, 161, 74), (150, 142, 128), (120, 112, 100)

# the device: 520 px wide, centred
DW = 520
src = Image.open(os.path.join(HERE, "vita_front_nologos.png")).convert("RGBA")
S = DW / 3840.0                                    # positions below are in the original 3840 x 1732 illustration
dev = src.resize((DW, round(src.height * DW / src.width)), Image.LANCZOS)
DX, DY = (W - DW) // 2, 152

def at(x, y): return (DX + x * S, DY + y * S)

img = Image.new("RGBA", (W, H), (0, 0, 0, 0))

# the office, dimmed, in the Vita's screen
sx0, sy0 = at(759, 135); sx1, sy1 = at(3075, 1434)
shot = Image.open(os.path.join(ROOT, "docs", "screenshots", "1-office.png")).convert("RGB")
shot = shot.resize((round(sx1 - sx0), round(sy1 - sy0)), Image.LANCZOS).point(lambda v: int(v * 0.42))
img.alpha_composite(dev, (DX, DY))
img.paste(shot, (round(sx0), round(sy0)))

d = ImageDraw.Draw(img)
def font(px): return ImageFont.truetype(os.path.join(HERE, "VT323.ttf"), px)
F, FS, FB = font(21), font(18), font(24)

def text(x, y, s, f, fill, anchor="la"):
    d.text((x + 2, y + 2), s, font=f, fill=(0, 0, 0, 220), anchor=anchor)
    d.text((x, y), s, font=f, fill=fill + (255,), anchor=anchor)

def line(p0, p1, dot=True):
    d.line([p0, p1], fill=LINE + (255,), width=2)
    if dot:
        x, y = p1
        d.ellipse([x - 3.5, y - 3.5, x + 3.5, y + 3.5], fill=PINK + (255,))

def sym(kind, cx, cy, r=7, col=CREAM):
    c = col + (255,)
    if kind == "tri": d.polygon([(cx, cy - r), (cx - r, cy + r * 0.75), (cx + r, cy + r * 0.75)], outline=c, width=2)
    elif kind == "cir": d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=c, width=2)
    elif kind == "sq": d.rectangle([cx - r + 1, cy - r + 1, cx + r - 1, cy + r - 1], outline=c, width=2)
    elif kind == "x": d.line([(cx - r + 1, cy - r + 1), (cx + r - 1, cy + r - 1)], fill=c, width=2); d.line([(cx - r + 1, cy + r - 1), (cx + r - 1, cy - r + 1)], fill=c, width=2)
    elif kind in ("up", "down", "left", "right"):
        pts = {"up": [(0, -r), (-r, r * 0.6), (r, r * 0.6)], "down": [(0, r), (-r, -r * 0.6), (r, -r * 0.6)],
               "left": [(-r, 0), (r * 0.6, -r), (r * 0.6, r)], "right": [(r, 0), (-r * 0.6, -r), (-r * 0.6, r)]}[kind]
        d.polygon([(cx + x, cy + y) for x, y in pts], fill=c)

LX, RX = DX - 14, DX + DW + 14                     # the label columns end / start here

# shoulder buttons
text(LX, 104, "L", FB, PINK, "rs"); text(LX - 22, 104, "left door", F, CREAM, "rs")
line((LX + 4, 98), at(620, 30))
text(RX, 104, "R", FB, PINK, "ls"); text(RX + 22, 104, "right door", F, CREAM, "ls")
line((RX - 4, 98), at(3220, 30))

# the d-pad (a legend, one line to its middle)
rows = [("up", "breaker RESET"), ("left", "look / cameras"), ("down", "take a paper")]
y = 196
for kind, label in rows:
    if kind == "left":
        sym("left", LX - 34, y - 6, 6); sym("right", LX - 18, y - 6, 6)
    else:
        sym(kind, LX - 18, y - 6, 6)
    text(LX - 46, y, label, F, CREAM, "rs")
    y += 30
line((LX + 2, 220), at(363, 585))

# the left stick
text(LX, 318, "stick", FB, PINK, "rs"); text(LX - 62, 318, "look around", F, CREAM, "rs")
line((LX + 4, 312), at(330, 1041))

# the face buttons (a legend, one line to the cluster)
rows = [("tri", "camera tablet"), ("cir", "right hall light"), ("sq", "left hall light"), ("x", "blinds")]
y = 182
for kind, label in rows:
    sym(kind, RX + 12, y - 6, 7)
    text(RX + 30, y, label, F, CREAM, "ls")
    y += 30
text(RX + 30, y - 8, "on the tablet: jingle", FS, GREY, "ls")
line((RX - 2, 222), at(3471, 579))

# select / start, below the right side
sel, sta = at(3309, 1374), at(3516, 1374)
text(DX + DW - 40, DY + 268, "SELECT", FB, PINK, "rs"); text(DX + DW - 40, DY + 290, "mute Dean's call", F, CREAM, "rs")
line((DX + DW - 70, DY + 252), sel)
text(DX + DW + 6, DY + 268, "START", FB, PINK, "ls"); text(DX + DW + 6, DY + 290, "pause", F, CREAM, "ls")
line((DX + DW + 26, DY + 252), sta)

# the touch screen, inside it
cx, cy = (sx0 + sx1) / 2, (sy0 + sy1) / 2
text(cx, cy - 34, "TOUCH SCREEN", FB, PINK, "mm")
text(cx, cy - 4, "tap: the camera map,", F, CREAM, "mm")
text(cx, cy + 18, "papers and menus", F, CREAM, "mm")
text(cx, cy + 46, "drag: look around", F, CREAM, "mm")

out = os.path.join(ROOT, "assets", "controls.png")
img.save(out)
print("wrote", out, img.size)
