# Café Tin Heart: Closing Time — PS Vita port

Native C++ port of game 1 (`/home/claude/closing-time`, TypeScript + Three.js) for hacked Vitas (vitaGL, VitaSDK).
The code is rewritten; the art comes straight out of the running browser game.

## Layout
- `tools/export/extract.js` — runs inside the game page (Playwright): dumps nodes, meshes, PsxMaterials, textures
  (RGBA), lights, fog, posters and cams. Names the parts the game drives (shutters, fan, blinds, clock hands, buttons,
  LEDs, hall/café fixtures, lore papers, the heart...).
- `tools/export/export.py [--shots]` — loads game 1's dev server (:4174), writes `out/scene.json`; `--shots` also saves
  browser reference frames of the office (cast hidden) for side-by-side checks.
- `tools/export/pack.py` — merges identical materials, splits the building into 3 m world chunks per material, keeps
  named/moving parts separate, bakes lighting per vertex as one weight per light channel (9 scalar channels + a baked
  RGB for the café lights that never flicker), writes `assets/scene.tch`.
- `tools/font.py` — VT323 at 22/30/46 px (+ PlayStation button icons) -> `assets/vt323.fnt`.
- `tools/livearea.py` — bubble icon, LiveArea bg and gate image (8-bit palette PNGs) in `sce_sys/`.
- `src/` — `platform_vita.cpp` (vitaGL, SceCtrl, SceTouch, log to ux0:data/tinheart/log.txt), `platform_desktop.cpp`
  (headless Mesa GLES2 test build, scripted input, PNG frames), `render.*` (the PS1 pipeline: 360x272 target, vertex
  snap, affine UVs, fog, sRGB; post pass with 15-bit dither, vignette, grain, cam-feed static/scan/roll/chroma/warp),
  `scene.*`, `office.*` (office.ts + cafe.ts update), `view.h` (OfficeView), `cams.h` (CamSystem), `ui.*` (text/boxes).

## GitHub and VitaDB
- The version lives in `version.txt` (CMakeLists.txt makes the VPK's app version from it: 1.0.4 -> 01.04; the title
  screen shows it). `CHANGELOG.md` has a `## X.Y.Z` section per version: the release notes.
- `.github/workflows/build.yml`: every push builds the VPK (an artifact). On main, a version.txt without a release yet
  makes the release vX.Y.Z (TinHeart.vpk + How-to-install.txt) and POSTs secret + vpk_url to VitaDB's
  publish_nightly.php (VitaDB's CI webhook, https://www.rinnegatamante.eu/vitadb/#/contribute) when the repository
  has the Actions secret VITADB_SECRET. Run workflow (workflow_dispatch) sends the current version to VitaDB again.
- The licences screen replaces `{SOURCE}` in assets/licenses.txt with the repository's address (TINHEART_SOURCE_URL,
  passed by the workflow); the GPL/LGPL texts (LICENSES/) go into the VPK's licenses/ folder.
- VitaDB rules (contribute page): no copyright or open-source licence violations; AI use is labelled on the entry;
  entries come from issues on Rinnegatamante/VitaDB-contributions, or for CI entries by contacting Rinnegatamante
  (Discord, or rinnegatamante@gmail.com) for the entry and its secret.

## Building
- Toolchain: `/home/claude/vitasdk` (VitaSDK 2026.08 channel packages, installed with tools from
  `/home/claude/scripts/vita_pkg.py` after checking the channel's Ed25519 signature and each package's sha256).
- Vita: `export VITASDK=/home/claude/vitasdk PATH=$VITASDK/bin:$PATH; cmake -S . -B build-vita -G Ninja
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake && cmake --build build-vita` -> `build-vita/TinHeart.vpk`
- Desktop test: `cmake -S . -B build-desk -G Ninja && cmake --build build-desk`, then
  `build-desk/tinheart_test --data . --script "yaw=0;frames=20;shot=a.png;cam=1;frames=12;shot=b.png"`
- Desktop test scripts: `key=value;...;shot=file.png` steps (platform.h Script): yaw, cam, press/hold (L R SQ CI CR TR
  UP DN LT RT ST SE), tap=x,y, char, plus game commands (night=N, nocard=1, ai=a,b,c,d, skip=SECONDS, time, power,
  place=who,room,spot,variant, jump=who, fault=1, scare=1, pa=1, win=1, sfx=name, log=1, and from 1.0.6 freeze=1 (the
  AI stops, so place= stays put), collect=100 (the fifth heart), fan=1 (logs the fan, the heart label and the blackout)).
  `--wav out.wav` saves the mix.
- Shaders must stay inside vitaGL's GLSL translator: no arrays, no matrix indexing, no gl_FragCoord, full-component
  vector constructors, no identifiers named s/t/st/ss/tt/ts (its header #defines them).
  (The cast skinning shader is the one exception to "no arrays": a uniform vec4 array indexed per vertex works.)
- int() is not a truncation on the Vita: with fastint on (vglSetupRuntimeShaderCompiler's last argument), the compiler
  rounds to the nearest even number, so int(j + 0.5) gave j + 1 for every odd j: 1.0's exploding maids (every odd joint
  read its neighbour's matrix; emulating that on desktop gives the same picture). Confirmed on the hardware with the
  1.0.1 test build (SELECT on the title flipped GPU fixed / GPU old / CPU skinning: fixed and CPU right, CPU slower).
  floor() first, then int(): int(floor(x + 0.5)).
- Each step of a test script ends at its shot=; two press= in one step merge into one press.

## Milestones
- [x] M1 (0.1): the office and the 8 cams render like the browser game (side-by-side checked), lights flicker, fan,
  clock, doors/hall lights/blinds/tablet on the buttons, HUD text. Untested on hardware yet.
- [ ] M1.1: fixes from the first run on Karlo's Vita (performance, anything vitaGL does differently).
- [x] M2: the night (game.cpp, from main.ts): Night/power/clock + Faults (night.h), Director AI (ai.*), events, scares,
  the PA jingle, power-out + Parfait's finale, jumpscares, 6 AM / GAME OVER, saves (save.*), HUD + camera map + the
  voicemail box + night card (hud.*), menus (menu.*), the CRT screens drawn live (office.cpp, sprites from
  tools/export/crt.py), the paper trail (lore.*: per-night papers, taking them with a tap or d-pad down, the cards
  rendered from the browser game by tools/export/lore.py).
- [x] M3: the cast: VRM animatronics (cast.*), the Mover (walking the room graph), CamLife (stares), jumpscares.
- [x] M4: sound (audio.cpp): a WebAudio-like node engine, every sound of audio.ts rebuilt node for node and checked
  against the browser's own OfflineAudioContext render (levels/spectra/envelopes match; the master compressor is
  Chromium's DynamicsCompressor kernel, sample-exact). Voices: the Opus files transcoded to Vorbis (assets/voice),
  streamed with stb_vorbis. The Vita mixes on its own thread (user core 1) into a 48 kHz BGM port.
- [x] M5: menus (title, options rows, how to play, credits + licences, erase save, karlo mode, night select, custom
  night + challenges), the start-up screens, saves (ux0:data/tinheart/save.txt), extras (the cast viewer, jumpscares,
  voicemails, the paper archive, memories), the endings.
  - The memories (memory.*): memories/engine.ts + memories.ts as C++20 coroutines (co_await m.say/walk/reach/...),
    the 160x120 picture drawn on the CPU, scaled 4x nearest then smoothly to 720x544 (even pixels); played over
    everything after a night's first win (Menus::win's before hook), from Extras, and the goodbye + afterword after
    6 AM on Night 6 with the fifth heart. Side-by-side checked against the browser (text box, title cards).
  - Walter (walter.*): WalterEvent (walter.ts) + Ghost (ghost.ts) on the cast's fifth character "walter" (exported
    with the four: tools/export/extract_cast.js; poses as variants, named extras for his head / cane / eye
    materials), the stipple in the cast shader (Bayer 4x4 from the clip position, no gl_FragCoord), the crash
    (his face on a dying feed + "IS IT CLOSING TIME YET?"), the fifth seat in Extras > The Cast. Checked against the
    browser in the viewer, at table four, across the desk and lifted.
  - cast.tcc version 2: each material's own emission map (MToon multiplies emissive by it: VRoid's black 8x8 maps
    mean no glow, the hair's sheen map a pattern), and named extras per character.
- [x] M6 (1.0): release zip (TinHeart.vpk + How to install.txt). The link sets __sce_headroom (vita-elf-create
  needs room after the code for its module info).
- [x] 1.0.1: the skinning fix (above), and speed (1.0 ran at 30 fps on the Vita, vsync on, so a frame took over 16.7 ms):
  - the office is a cell (Renderer::setupOffice: doorways from the shutters, the window from the blinds): with the
    camera inside, scene parts and animatronics outside it whose screen box misses all three openings are skipped
    (the office view went from ~385 draws to ~70-245; pixel-identical, checked over yaw sweeps, maids at the doors and
    window, lights, shutters and blinds: TINHEART_NOCELL=1 turns it off in the desktop build);
  - Game::frame animates only the maids the last frame's camera could see every frame (the rest every 4th frame, in
    turn, with the time they're owed); CastRenderer::draw catches up anyone a new view finds (TINHEART_ANIMALL=1:
    everyone every frame, for comparing frames with 1.0, which then match exactly);
  - the post pass has a lite build for the office (no feed effects: one texture fetch), same picture;
  - drawScene sets a material's uniforms and state once per run of parts sharing it;
  - Options > FPS counter adds a line: game / anim / 3d / post / ui / swap milliseconds and the draw count (on the
    Vita, from the real clock; the desktop build's clock is simulated, so it shows zeros and swap 33.3).
- [x] 1.0.2 (1.0.1 ran 55-60 in places but dropped to ~30 in others; the goal is a steady 60 everywhere):
  - the post pass draws at 360x272 into its own target, then FS_BLIT scales it up and adds the per-line parts
    (scanlines, bent by the warp, then flash and fade): 4x fewer pixels through the heavy shader. The office and the
    cast viewer come out the same (max 1/255); the feeds differ only in the static's random pattern and jitter rows;
  - Scene::batchStatic merges the baked opaque parts by material and region (Renderer::batchRegion: the office's own
    parts, then an 8 m grid) at load: 316 baked draws -> 145, views ~130-190 draws (from ~175-295); pixel-identical
    over 13 views (TINHEART_NOBATCH=1 turns it off in the desktop build);
  - the cast shader blends the joints' rows first, then bends once (half the maths; a few pixels move by one snap);
  - switched-off lights don't take one of a maid's 4 light slots; a maid's lights are set once per pass;
  - maids on screen are animated every other frame (30 a second; every frame in a jumpscare), off screen every 4th;
  - baked parts' matrices are set once per frame (their world is the identity);
  - no "N draws" log line every 5 s on the Vita (each one opened log.txt: a hitch); the FPS counter shows the worst
    frame of its 2 s window.
- [x] 1.0.3 (1.0.2 ran a steady 55-58: a few frames a second still went over 16.7 ms; no photos of the counter, so
  this one cuts the remaining big costs blind):
  - the cast's animation runs on a worker thread (plat::workerStart/workerWait; on the Vita a thread on core 2,
    SCE_KERNEL_CPU_MASK_USER_2, the audio thread is on core 1; if it can't be made the job runs inline and the log
    says so). Game::frame queues the cast updates, starts the worker, then does Walter and draws the scene; the
    renderer waits for the worker (Renderer::beforeCast) just before it draws the cast, and Game::frame waits again
    at the end. newlib's malloc locks and keeps a reent (rand state) per thread, so the worker seeds its own rand.
    Desktop: synchronous unless TINHEART_THREADS=1 (a real thread); TSAN over the title, cams, office, doors and a
    jumpscare: 0 races. Frames match 1.0.2 exactly when synchronous;
  - affineMul/affineInverse (mathx.h) for the bone and spring maths (computeWorld, hangers, springs): the inverse
    is ~9x cheaper than the general one; collider positions are placed once per update (only colliders on spring
    bones each check), the spring centre's inverse is cached. Pixel-identical (bar the version digit);
  - far copies of the maids' meshes (Cast::load, buildLod: vertex clustering by position cell, normal bin, UV patch
    and main joint; collapsed triangles dropped) at 3% and 5% of the model's size, for draws without morphs; a copy is
    kept only if it has a quarter fewer vertices. CastRenderer picks one by on-screen height (under 110 px: level 1,
    under 60 px: level 2). Parfait 26262 vertices -> 13286 / 7802. Only small maids change; TINHEART_LOD=0 off,
    2 / 3 force a level (desktop).
- Test hooks: memory=N, memauto=1 (text advances, the player walks to the marker), walter=1 (he sits down now),
  walterarm=HOUR, walterpose=stand|wait|lifted|table, cam3d=px,py,pz,tx,ty,tz,fov (look through a camera),
  hidemenus=1, viewer=N.
