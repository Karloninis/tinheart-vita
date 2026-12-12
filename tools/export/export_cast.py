"""Export the animatronics from the running game for the Vita port (game 1's dev server on :4174).
writes tools/export/out/cast.json; with --shots also browser reference frames of each one standing behind the desk
(steady office lights, base pose, no twitches) seen from the guard's chair, for side-by-side checks."""
import base64, json, os, sys, time
from playwright.sync_api import sync_playwright

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out"); os.makedirs(OUT, exist_ok=True)
REF = """(id) => {
  const C = closingTime, THREE = C.THREE, O = C.office;
  for (const [k, a] of Object.entries(C.chars)) a.root.visible = k === id;
  const a = C.chars[id];
  a.twitchOn = false; a.motion = 'still'; a.lookTarget = null; a.scream = 0; a.glow = 1;
  a.setVariant(''); a.place(0, -1.9, 0);
  a.update(0.001);
  O.reset();
  const L = O.lights; L.bulb.intensity = 5.2; L.lamp.intensity = 1.4; L.screen.intensity = 0.5; L.ambient.intensity = 1.0;
  L.hall.left.intensity = 0; L.hall.right.intensity = 0;
  const cam = new THREE.PerspectiveCamera(40, 4 / 3, 0.05, 40);
  cam.position.set(0, 1.2, 0.1); cam.lookAt(0, 1.3, -1.9);
  C.pipe.fx.vignette = 0.45; C.pipe.fx.grain = 0; C.pipe.fx.staticAmt = 0; C.pipe.fx.scan = 0; C.pipe.fx.warp = 0; C.pipe.fx.chroma = 0; C.pipe.fx.roll = 0; C.pipe.fx.jitter = 0; C.pipe.fx.flash = 0; C.pipe.fx.fade = 0; C.pipe.fx.tint.setRGB(1, 1, 1);
  C.pipe.render(C.scene, cam, 0);
  return C.pipe.renderer.domElement.toDataURL('image/png');
}"""

with sync_playwright() as p:
    b = p.chromium.launch(executable_path="/usr/bin/google-chrome", headless=True, args=["--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist"])
    pg = b.new_page(viewport={"width": 640, "height": 480})
    errs = []
    pg.on("pageerror", lambda e: errs.append(str(e)))
    pg.goto("http://127.0.0.1:4174/?nosplash")
    pg.wait_for_function("window.closingTime && document.querySelector('.menu-btn') && !document.querySelector('.menu-btn').disabled", timeout=240000)
    data = pg.evaluate(open(os.path.join(HERE, "extract_cast.js")).read())
    json.dump(data, open(os.path.join(OUT, "cast.json"), "w"))
    for id, c in data["cast"].items():
        nm = sum(1 for m in c["meshes"] if not m.get("sprite"))
        print(id, "nodes", len(c["nodes"]), "meshes", nm, "materials", len(c["materials"]), "humanoid", len(c["humanoid"]), "joints", len(c["joints"]), "colliders", len(c["colliders"]))
    print("textures", len(data["textures"]), "morphs", data["morphs"])
    if "--shots" in sys.argv:
        for id in data["cast"]:
            url = pg.evaluate(REF, id)
            open(os.path.join(OUT, f"ref_cast_{id}.png"), "wb").write(base64.b64decode(url.split(",", 1)[1]))
        print("shots written")
    print("page errors:", errs[:3])
    b.close()
