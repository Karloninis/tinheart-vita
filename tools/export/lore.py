"""The paper trail for the Vita port, from the browser game itself: each clipping's night / secret flag / room / title
(game/lore.ts) as assets/lore.txt, and every readable card (ui/clipCard.ts, newspaper layout, halftone photo, fonts and
all) rendered at the Vita's scale (--u = 544/240 px) as assets/cards/clip_<i>.png and assets/cards/heart.png.
usage: python3 lore.py   (game 1's dev server on :4174)
lore.txt: one line per clipping: "<index>|<night>|<secret 0/1>|<room>|<kind>|<title>"; then "MAIN <n>" and "SECRET <i>"."""
import json, os, time
from playwright.sync_api import sync_playwright

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
OUT = os.path.join(ROOT, "assets", "cards")
os.makedirs(OUT, exist_ok=True)
U = 544 / 240

with sync_playwright() as p:
    b = p.chromium.launch(executable_path="/usr/bin/google-chrome", headless=True, args=["--use-angle=swiftshader", "--enable-unsafe-swiftshader"])
    pg = b.new_page(viewport={"width": 960, "height": 544})
    pg.goto("http://127.0.0.1:4174/?nosplash")
    pg.wait_for_function("window.closingTime && document.querySelector('.menu-btn')", timeout=240000)
    data = pg.evaluate("""async () => {
      const L = await import('/src/game/lore.ts');
      return { clips: L.CLIPPINGS.map((k, i) => ({ night: k.night, secret: !!k.secret, room: L.CLIP_PLACES[i].room, kind: k.kind, title: k.title })),
               main: L.MAIN_PAPERS, secret: L.SECRET, heart: L.HEART };
    }""")
    lines = [f"{i}|{c['night']}|{1 if c['secret'] else 0}|{c['room']}|{c['kind']}|{c['title']}" for i, c in enumerate(data["clips"])]
    lines += [f"MAIN {data['main']}", f"SECRET {data['secret']}"]
    open(os.path.join(ROOT, "assets", "lore.txt"), "w", encoding="utf-8").write("\n".join(lines) + "\n")
    # a clean screen at the Vita's scale: hide the menus, size #screen to 4:3 of 544 px
    pg.evaluate("""(u) => {
      const s = document.getElementById('screen');
      s.style.width = (240 * u * 4 / 3) + 'px'; s.style.height = (240 * u) + 'px'; s.style.setProperty('--u', u + 'px');
      document.querySelectorAll('.menu-layer').forEach((e) => e.style.display = 'none');
      // nothing behind the card: no 3D canvas, no other UI, a transparent page
      document.getElementById('game').style.display = 'none';
      for (const e of document.getElementById('ui').children) e.style.visibility = 'hidden';
      document.documentElement.style.background = 'transparent'; document.body.style.background = 'transparent'; s.style.background = 'transparent';
      const st = document.createElement('style'); st.textContent = '.clip-card { visibility: visible !important; }'; document.head.appendChild(st);
    }""", U)
    pg.evaluate("""async () => {
      const C = await import('/src/ui/clipCard.ts');
      window.__card = new C.ClipCard(document.getElementById('ui'));
      await document.fonts.ready;
    }""")
    ids = list(range(len(data["clips"]))) + [data["heart"]]
    for i in ids:
        # the real header/footer stay in (they take part in fitting the card to the screen); only the card is saved
        pg.evaluate("(i) => window.__card.show(i, 12, 12)", i)
        time.sleep(0.6)
        el = pg.query_selector(".clip-card .clip")
        name = "heart.png" if i == data["heart"] else f"clip_{i}.png"
        el.screenshot(path=os.path.join(OUT, name), omit_background=True)
        bb = el.bounding_box()
        print(name, int(bb["width"]), "x", int(bb["height"]))
    b.close()
print("lore.txt +", len(ids), "cards")
