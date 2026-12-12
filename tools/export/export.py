"""Export Café Tin Heart's environment for the Vita port, straight from the running game.
usage: python3 export.py [--shots]   (game 1's dev server on :4174)
writes tools/export/out/scene.json (raw dump for pack.py) and, with --shots, browser reference frames of the office
view (cast hidden) for comparing against the port's own renders."""
import json, os, sys, time
from playwright.sync_api import sync_playwright

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out"); os.makedirs(OUT, exist_ok=True)
URL = "http://127.0.0.1:4174/"
HIDE = ".call-box,.mute-call,.clip-card,.hud-alert,.hud-help,.intro-card,.click-to-play,.flip-bar,.cam-patience,.game-hud,.cam-map,.touch-pad{display:none!important}"
SHOT_YAWS = [0.0, 0.6, -0.6, 1.08, -1.08]

with sync_playwright() as p:
    b = p.chromium.launch(executable_path="/usr/bin/google-chrome", headless=True, args=["--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist", "--autoplay-policy=no-user-gesture-required"])
    pg = b.new_page(viewport={"width": 640, "height": 480})
    errs = []
    pg.on("pageerror", lambda e: errs.append(str(e)))
    pg.goto(URL + "?nosplash")
    pg.wait_for_function("window.closingTime && document.querySelector('.menu-btn') && !document.querySelector('.menu-btn').disabled", timeout=240000)
    data = pg.evaluate(open(os.path.join(HERE, "extract.js")).read())
    with open(os.path.join(OUT, "scene.json"), "w") as f:
        json.dump(data, f)
    print("nodes", len(data["nodes"]), "geoms", len(data["geoms"]), "materials", len(data["materials"]), "textures", len(data["textures"]),
          "lights", len(data["lights"]), "other material kinds", data["otherKinds"])
    if "--shots" in sys.argv:
        E = pg.evaluate
        E("() => { const s = document.createElement('style'); s.textContent = %s; document.head.appendChild(s); }" % json.dumps(HIDE))
        E("closingTime.startNight(1)"); time.sleep(5)
        E("""() => { const C = closingTime, d = C.director;
          for (const id of ['parfait','mint','yuzu','goma']) d.agents[id].ai = 0;
          C.faults.enabled = false; for (const a of Object.values(C.chars)) a.root.visible = false; }""")
        for yaw in SHOT_YAWS:
            E("(y) => { const C = closingTime; C.cams.up = false; C.cams.anim = 0; C.view.look(y); C.view.mouse.set(0, 0); }", yaw)
            time.sleep(0.8)
            # keep the characters hidden (the game re-shows them as it places them)
            E("() => { for (const a of Object.values(closingTime.chars)) a.root.visible = false; }"); time.sleep(0.3)
            pg.screenshot(path=os.path.join(OUT, f"ref_office_{yaw:+.2f}.png"))
        print("shots written")
    print("page errors:", errs[:3])
    b.close()
