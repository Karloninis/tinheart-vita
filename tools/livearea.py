"""LiveArea art for the Vita bubble, from the game's own icon and cover, with the title in the game's VT323 font.
The Vita wants 8-bit palette PNGs at fixed sizes: icon0 128x128, bg 840x500, startup 280x158."""
import os
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SYS = os.path.join(ROOT, "sce_sys"); LA = os.path.join(SYS, "livearea", "contents")
os.makedirs(LA, exist_ok=True)
VT = "/home/claude/closing-time/node_modules/@fontsource/vt323/files/vt323-latin-400-normal.woff2"
BG = (26, 12, 20)


def pal(im, path):
    im.convert("RGB").quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG).save(path, optimize=True)


def logo(d, x, y, scale, shadow=2):
    sub, main, tag = ImageFont.truetype(VT, int(14 * scale)), ImageFont.truetype(VT, int(40 * scale)), ImageFont.truetype(VT, int(12 * scale))
    s = int(shadow * scale / 2) or 1
    def txt(xy, t, f, col, spacing=0):
        cx = xy[0]
        for ch in t:
            d.text((cx + s, xy[1] + s), ch, font=f, fill=(0, 0, 0))
            d.text((cx, xy[1]), ch, font=f, fill=col)
            cx += d.textlength(ch, font=f) + spacing
    txt((x, y), "CAFÉ", sub, (244, 166, 187), spacing=int(3 * scale))
    txt((x, y + int(13 * scale)), "TIN HEART", main, (255, 230, 236))
    txt((x, y + int(48 * scale)), "closing time", tag, (201, 161, 74))


# icon: the game's icon on its dark square
ico = Image.open("/home/claude/closing-time/launcher/icon.ico")
ico.size = max(ico.ico.sizes())
art = ico.convert("RGBA")
icon = Image.new("RGBA", (128, 128), BG + (255,))
a = art.resize((112, 112), Image.LANCZOS)
icon.alpha_composite(a, (8, 8))
pal(icon, os.path.join(SYS, "icon0.png"))

# bg: Parfait from the cover, darkened towards the left where the title sits
cov = Image.open("/home/claude/itch/cover_bg.png").convert("RGB")
w, h = cov.size
k = 840 / w
cov = cov.resize((840, int(h * k)), Image.LANCZOS).crop((0, 60, 840, 560))
# Parfait moves to the right third, the title gets the dark left side
canvas = Image.new("RGB", (840, 500), BG)
canvas.paste(cov, (190, 0))
shade = Image.new("L", (840, 500))
sd = ImageDraw.Draw(shade)
for x in range(840):
    sd.line([(x, 0), (x, 500)], fill=int(255 * min(1.0, max(0.0, (430 - x) / 240))))
bg = Image.composite(Image.new("RGB", (840, 500), BG), canvas, shade)
d = ImageDraw.Draw(bg)
logo(d, 36, 160, 2.2)
pal(bg, os.path.join(LA, "bg.png"))

# startup gate: the office at night with the title
off = Image.open("/home/claude/itch/Screenshot 1 - The office.png").convert("RGB")
off = off.resize((280, 210), Image.LANCZOS).crop((0, 26, 280, 184)).filter(ImageFilter.GaussianBlur(0.6))
dark = Image.new("RGB", off.size, BG)
off = Image.blend(off, dark, 0.45)
d = ImageDraw.Draw(off)
logo(d, 14, 34, 1.45)
pal(off, os.path.join(LA, "startup.png"))

open(os.path.join(LA, "template.xml"), "w").write("""<?xml version="1.0" encoding="utf-8"?>
<livearea style="a1" format-ver="01.00" content-rev="1">
  <livearea-background>
    <image>bg.png</image>
  </livearea-background>
  <gate>
    <startup-image>startup.png</startup-image>
  </gate>
</livearea>
""")
print("livearea written:", sorted(os.listdir(LA)), "+ icon0.png")
