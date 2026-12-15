#include "game.h"
#include "stb_image.h"
#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <sstream>

namespace {
const float PI = 3.14159265f;

// how loud footsteps are by where she arrives (west = left speaker, east = right): pan, nearness
struct Step { float pan, near; };
Step stepFor(Room r) {
  switch (r) {
    case R_WESTHALL: return {-0.7f, 0.3f};
    case R_EASTHALL: return {0.7f, 0.3f};
    case R_WESTDOOR: return {-0.85f, 0.9f};
    case R_EASTDOOR: return {0.85f, 0.9f};
    case R_DINING: return {0, 0.12f};
    case R_LANE: return {-0.6f, 0.06f};
    case R_RECEPTION: return {-0.7f, 0.08f};
    case R_WINDOW: return {-0.3f, 0.55f};
    case R_KITCHEN: return {0.6f, 0.06f};
    case R_DRESSING: return {0.7f, 0.08f};
    default: return {0, 0};
  }
}
// a line under the night card for what's new tonight (the Vita's buttons)
std::string nightTip(int n) {
  switch (n) {
    case 1: return "\xe2\x96\xb3 cameras \xc2\xb7 L / R shutters \xc2\xb7 \xe2\x96\xa1 / \xe2\x97\x8b hall lights";
    case 2: return "new: play the caf\xc3\xa9 jingle from the camera tablet (\xc3\x97)";
    case 3: return "new: knocking at the window? \xc3\x97 rolls the blinds down";
    case 4: return "new: breaker faults \xc2\xb7 \xe2\x96\xb2 on the d-pad hits RESET on the breaker box";
    default: return "";
  }
}
// where each one stands at a door, nudged off the spot (main.ts NUDGE)
void nudge(AgentId id, Room r, float& nx, float& nz) {
  nx = nz = 0;
  if (id == A_PARFAIT && (r == R_WESTDOOR || r == R_EASTDOOR)) nz = -0.3f;
  if (id == A_MINT && r == R_WESTDOOR) { nx = 0.15f; nz = 0.3f; }
  if (id == A_GOMA && r == R_EASTDOOR) nz = 0.22f;
}
const float AFFINE[3] = {0, 0.6f, 1};
const float WOBBLE[3][2] = {{0, 0}, {320, 240}, {160, 120}};
}  // namespace

// ======================================================================== setup
namespace {
GLuint loadPng(const char* path) {
  std::vector<uint8_t> png = plat::readFile(path);
  int w = 0, h = 0, n = 0;
  unsigned char* px = png.empty() ? nullptr : stbi_load_from_memory(png.data(), (int)png.size(), &w, &h, &n, 4);
  if (!px) { plat::log("no picture %s", path); return 0; }
  GLuint t = 0;
  glGenTextures(1, &t);
  glBindTexture(GL_TEXTURE_2D, t);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  stbi_image_free(px);
  return t;
}
const char* const VOICES[] = {"voice/night1.ogg", "voice/night2.ogg", "voice/night3.ogg", "voice/night4.ogg", "voice/night5.ogg",
                              "voice/night6.ogg", "voice/epilogue.ogg", "voice/walter.ogg"};
}  // namespace

// (1.0.5) Only what the first screen needs happens here. Everything else loads a step at a time behind the start-up
// screens (loadStep, from frame), so the Vita's start-up spinner goes as soon as the game starts, the screens keep
// moving, and nothing is left to load in the middle of a night (the papers' pictures and Dean's calls used to be).
bool Game::init() {
  loadStart = plat::now();
  plat::cachePrepare(std::string(TINHEART_VERSION) + " " + __DATE__ + " " + __TIME__);  // a new build: shaders compile again
  ui.init();
  controlsTex = loadPng("assets/controls.png");
  save = loadSave();
  menus.onPress = []() { audio.click(); };
  // the events the AI raises (main.ts events)
  events.moved = [this](AgentId id, Room from, Room to) {
    if (from != R_OFFICE) cams.disturb(from);
    if (to != R_OFFICE) cams.disturb(to);
    Agent& ag = director->agent(id);
    // little victories and fair warnings
    if (id == A_GOMA && ag.variant == "flee") { if (from == R_EASTDOOR) { audio.yelp(0.85f); saves++; } audio.scurry(0.8f); return; }
    if (id == A_GOMA && to == R_EASTDOOR) audio.whimper(0.85f);
    if (id == A_PARFAIT && to == R_OFFICE) audio.inside();
    if (id == A_PARFAIT && (from == R_WESTDOOR || from == R_EASTDOOR) && to == R_DINING) { audio.sadTune(from == R_WESTDOOR ? -0.8f : 0.8f); saves++; }
    if (id == A_MINT && (from == R_WESTDOOR || from == R_WINDOW) && to == R_RECEPTION) { audio.hmph(from == R_WINDOW ? -0.2f : -0.8f); saves++; }
    if (id == A_YUZU && ag.variant == "run") { audio.skates(-0.7f, Yuzu::RUN); return; }
    if (id == A_YUZU && ag.variant == "ready" && from == to) audio.rev(-0.65f);  // crouched: about to go
    if (from == to) return;
    Step st = stepFor(to);
    if ((to == R_WESTHALL || to == R_EASTHALL) && ag.spot >= 2) st.near = 0.55f;
    audio.step(st.pan, st.near);
  };
  events.bang = [this](AgentId id, Side side) {
    bool y = id == A_YUZU;
    if (y) saves++;
    view.shake = std::max(view.shake, y ? 0.8f : 0.45f);
    audio.bang(side, y);
    office.bang(side, y ? 1.7f : 1);
    // each bang on a shut door costs power: Yuzu's 3%, Mint's 2%
    night.power = std::max(0.0f, night.power - (y ? 3 : 2));
  };
  events.scratch = [this](AgentId) { audio.scratch(0.85f); office.bang(S_RIGHT, 0.3f); };
  events.attack = [this](AgentId id) { startJump(id); };
  events.knock = [this](AgentId) {
    audio.knock();
    if (chars[A_MINT]) chars[A_MINT]->knock();
    view.shake = std::max(view.shake, 0.06f);
  };
  int zero[A_COUNT] = {0, 0, 0, 0};
  director.reset(new Director(zero, NightFeatures()));
  for (int i = 0; i < A_COUNT; i++) { standRoom[i] = R_COUNT; standSpot[i] = -1; }
  // the content warning, the controls and the creators' thank-you, which can't be skipped until loading is done
  splash.controls = controlsTex;
  splash.locked = true;
  splash.run(nullptr);
  return true;
}

// one piece of the loading; true once it's all done
bool Game::loadStep() {
  const int R0 = 1, R1 = R0 + Renderer::INIT_STEPS;  // the renderer's steps (its shader programs, one each)
  int ph = loadPhase;
  if (ph == 0) {
    sceneData = plat::readFile("assets/scene.tch");
    if (!scene.load(sceneData)) plat::log("could not load the scene");
  } else if (ph >= R0 && ph < R1) {
    gfx.initStep(ph - R0);
  } else if (ph == R1) {
    office.bind(scene);
    gfx.setupOffice(scene);  // the office's walls hide the café except through its doorways and window
    gfx.beforeCast = [this] { finishAnim(); };
  } else if (ph == R1 + 1) {
#ifndef __vita__
    if (!getenv("TINHEART_NOBATCH"))  // test build: TINHEART_NOBATCH=1 draws every baked part on its own
#endif
      scene.batchStatic(sceneData, [this](const V3& lo, const V3& hi) { return gfx.batchRegion(lo, hi); });
    std::vector<uint8_t>().swap(sceneData);
  } else if (ph == R1 + 2) {
    cams.bind(scene);
    camUI.init(scene);
    lore.bind(scene);
  } else if (ph == R1 + 3) {
    if (!cast.beginLoad(plat::readFile("assets/cast.tcc"))) plat::log("could not load the cast");
  } else if (ph == R1 + 4) {
    if (!cast.loadStep()) return false;  // a few textures or one character a step
    if (!cast.ok) plat::log("could not load the cast");
  } else if (ph == R1 + 5) {
    gfx.cast = &cast;
    for (int i = 0; i < A_COUNT; i++) {
      chars[i] = cast.get(AGENT_NAMES[i]);
      if (chars[i]) chars[i]->visible = false;
    }
    castReady = chars[0] && chars[1] && chars[2] && chars[3];
    walter.bind(cast);
  // Dean's voicemails (subtitles; the voice itself comes with the sound)
  std::vector<uint8_t> vm = plat::readFile("assets/voicemail.txt");
  std::stringstream in(std::string(vm.begin(), vm.end()));
  std::string line;
  while (std::getline(in, line)) {
    if (line.size() < 3) continue;
    std::stringstream ls(line.substr(2));
    if (line[0] == 'N') {
      Voicemail v;
      ls >> v.key >> v.duration >> v.file;
      voicemails.push_back(v);
    } else if (line[0] == 'L' && !voicemails.empty()) {
      VmLine l;
      ls >> l.start >> l.end;
      std::getline(ls, l.text);
      if (!l.text.empty() && l.text[0] == ' ') l.text.erase(0, 1);
      voicemails.back().lines.push_back(l);
    }
  }
  } else if (ph == R1 + 6) {
    audio.init();
    applySettings();
  } else if (ph == R1 + 7) {
    // Dean's calls and Walter's line, read now rather than when they start
    const int n = (int)(sizeof VOICES / sizeof VOICES[0]);
    if (loadSub < n) { audio.preloadVoice(VOICES[loadSub++]); return false; }
    loadSub = 0;
  } else if (ph == R1 + 8) {
    // the papers' pictures (and the fifth heart's), decoded now rather than when one's picked up
    const int n = (int)lore.clips.size();
    if (loadSub <= n) { CardImage::preload(loadSub < n ? loadSub : HEART); loadSub++; return false; }
    loadSub = 0;
  } else {
    showTitle();
    loaded = true;
    splash.locked = false;
    plat::cacheDone();
    plat::log("loaded in %.2f s", plat::now() - loadStart);
    return true;
  }
  loadPhase++;
  return false;
}
// the little clock in the corner while it loads (like the one in the corner of FNAF's loading screens): a ring of
// pixels with a hand that ticks round every three seconds and a short one that creeps
void Game::drawLoadClock(Ui& ui, float alpha) {
  if (alpha <= 0) return;
  const int N = 15;
  const float c = 3, x0 = 960 - 22 - N * c, y0 = Ui::H - 20 - N * c;
  bool on[N][N] = {};
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float d = std::sqrt((float)((x - 7) * (x - 7) + (y - 7) * (y - 7)));
      if (d >= 5.6f && d < 7.0f) on[y][x] = true;
    }
  int tick = (int)(t / 0.25f);
  const float step = 6.2831853f / 12;
  auto hand = [&](float a, float len) {
    for (float r = 0; r <= len; r += 0.5f) {
      int x = (int)std::lround(7 + std::sin(a) * r), y = (int)std::lround(7 - std::cos(a) * r);
      if (x >= 0 && x < N && y >= 0 && y < N) on[y][x] = true;
    }
  };
  hand(tick * step, 4.6f);
  hand((tick / 12) * step + 1.2f, 3.0f);
  V3 col = rgb(0xe8e2d0);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++)
      if (on[y][x]) ui.rect(x0 + x * c, y0 + y * c, c, c, col, alpha * 0.85f);
}

void Game::openControls() { controlsOpen = true; }
void Game::drawControls(Ui& ui) {
  ui.rect(0, 0, 960, Ui::H, V3(0, 0, 0), 1);
  ui.text(FS_BIG, 480, 26, "CONTROLS", rgb(0xf4a6bb), 1, AL_CENTER);
  ui.image(controlsTex, 0, 0, 960, Ui::H, 1);
  ui.text(FS_TINY, 480, Ui::H - 9 * Ui::U - 18, "press any button or tap to go back", rgb(0x5e574a), 1, AL_CENTER);
}

void Game::applySettings() {
  const Settings& s = save.settings;
  gfx.psx.snapX = WOBBLE[s.wobble][0]; gfx.psx.snapY = WOBBLE[s.wobble][1];
  gfx.psx.dither = s.dither ? 1 : 0;
  gfx.psx.affine = AFFINE[s.affine];
  audio.setVolume(s.volume);
}

const Game::Voicemail* Game::voicemailFor(const std::string& key) const {
  for (auto& v : voicemails) if (v.key == key) return &v;
  return nullptr;
}

// ======================================================================== flow (the title and the menus: game_menus.cpp)
void Game::startNight(int n) {
  nightNo = n;
  splash.active = false; viewer = -1; archiveCard.free();
  night = Night(nightConfig(std::min(n, 6)));
  if (n == 7) { feat = NightFeatures(); feat.window = true; feat.faults = true; feat.cap = 4; }
  else feat = nightFeatures(n);
  director.reset(new Director(n == 7 ? customLevels : NIGHT_AI[n], feat));
  faults = Faults(feat.faults);
  paCD = 0; scareT = 50 + frand() * 30;
  office.reset(); office.setNight(n);
  heartHeld = false; hud.heart(false); heartTuneT = -1;
  walterEv.arm(n, frand(), frand()); crash = Crash(); walter.show(false);
  lore.walterHat(true);
  lore.setNight(n, lore.cluesFor(n, save.lore, frand()), lore.heartOut(n, save.lore, false)); clipCard.hide();
  cams.up = false; cams.anim = 0;
  holdT = 3; endShown = false; saves = 0; finale = Finale(); jump = Jump(); overT = -1;
  for (int i = 0; i < A_COUNT; i++) {
    placed[i].clear(); standRoom[i] = R_COUNT; standSpot[i] = -1;
    if (chars[i]) { chars[i]->scream_ = 0; chars[i]->glow = 1; chars[i]->hasLook = false; }
  }
  life.reset(); mover.resetAll();
  menus.hide(); callBox.hide(); call = Call(); voice.boost = 0;
  char nm[32];
  if (n == 7) snprintf(nm, sizeof nm, "Custom Night"); else snprintf(nm, sizeof nm, "Night %d", n);
  card.start(nm, nightTip(n));
  hud.setVisible(true); hud.message(""); hud.alert("", 0);
  CamSystem::officeFx(gfx.fx); gfx.fx.flash = 0;
  view.look(0);
  audio.stopMusic(); audio.startAmbience();
  state = G_NIGHT;
  // Dean calls on nights 1-6: the phone rings, the machine picks up, his message plays
  char key[8];
  snprintf(key, sizeof key, "%d", n);
  callT = voicemailFor(key) ? 4.2f : -1;
}

bool Game::live() const { return castReady && state == G_NIGHT && night.state == NS_RUNNING && !jump.on; }
bool Game::canAct() const { return live() && !office.isFailing() && !cams.up && holdT <= 0; }
// pressing an office button with the tablet up drops the tablet first (then the button works straight away)
void Game::dropTablet() { if (cams.up && live() && !office.isFailing() && holdT <= 0) toggleCams(); }
void Game::toggleCams() {
  if (!live() || office.isFailing() || holdT > 0) return;
  cams.toggle(); audio.tablet(cams.up);
}
// a tripped system: its buttons just buzz
bool Game::dead(int kind) {
  if (!faults.down(kind)) return false;
  audio.dead(); hud.alert(std::string(faultName(kind)) + " DOWN\n" + resetHint(), 3);
  return true;
}
void Game::toggleDoor(int s) {
  dropTablet();
  if (!canAct() || dead(F_DOORS)) return;
  office.setDoor(s, !office.doorClosed(s));
  audio.shutter(s, office.doorClosed(s));
  if (office.doorClosed(s)) view.shake = std::max(view.shake, 0.25f);
}
void Game::toggleLight(int s) {
  dropTablet();
  if (!canAct() || dead(F_LIGHTS)) return;
  audio.click();
  bool on = !office.hallOn[s];
  office.hallOn[0] = office.hallOn[1] = false;
  office.hallOn[s] = on;
  if (on) view.glance(s == S_LEFT ? 1 : -1);
}
void Game::toggleBlinds() {
  dropTablet();
  if (!canAct()) return;
  office.blindsClosed = !office.blindsClosed;
  audio.blinds(office.blindsClosed);
}
// RESET on the breaker box (reachable with the tablet up too: it's right there on the desk)
void Game::pressReset() {
  if (!live() || office.isFailing() || holdT > 0) return;
  audio.click();
  if (!faults.reset()) return;
  audio.breaker(faults.rebootT);
  office.setFault(faults.active, true);
  char b[64];
  snprintf(b, sizeof b, "rebooting %s\xe2\x80\xa6", faultName(faults.active));
  hud.alert(b, faults.rebootT);
}
// the café jingle over the PA, in the room on the tablet
void Game::playPA() {
  if (!live() || !cams.viewing() || faults.down(F_CAMS) || paCD > 0) return;
  Room room = cams.room();
  paCD = 14;
  night.power = std::max(0.0f, night.power - 2);
  audio.jingle(roomPan(room));
  cams.disturb(room, 0.5f);
  std::vector<std::string> heard = director->jingle(room, events);
  std::string msg;
  for (size_t i = 0; i < heard.size(); i++) msg += (i ? "\n\xe2\x99\xaa " : "\xe2\x99\xaa ") + heard[i];
  hud.toast(heard.empty() ? "\xe2\x99\xaa nobody heard it" : msg, 3.2f);
}
void Game::selectCam(int i) {
  int n = (int)scene.cams.size();
  if (!n) return;
  i = ((i % n) + n) % n;
  if (i != cams.current) audio.camSwitch();
  cams.select(i);
}

void Game::updateFaults(float dt) {
  Director& d = *director;
  auto near = [](const Agent& ag, Room door, Room hall) { return ag.room == door || (ag.room == hall && ag.spot >= 2); };
  bool avoidDoors = d.yuzu.stage >= 2 || d.yuzu.sprint >= 0;
  for (int i = 0; i < A_COUNT; i++) {
    const Agent& a = d.agent((AgentId)i);
    if (near(a, R_WESTDOOR, R_WESTHALL) || near(a, R_EASTDOOR, R_EASTHALL)) avoidDoors = true;
  }
  bool avoidLights = near(d.goma, R_EASTDOOR, R_EASTHALL);
  int r = faults.update(dt, avoidDoors, avoidLights);
  if (r == F_FIXED) { audio.fixed(); office.setFault(-1, false); hud.alert("all systems back online", 2.5f); return; }
  if (r == F_NONE) return;
  audio.faultAlarm();
  office.setFault(r, false);
  hud.alert(std::string(faultName(r)) + " DOWN\n" + resetHint(), 6);
  if (r == F_LIGHTS) office.hallOn[0] = office.hallOn[1] = false;
  if (r == F_CAMS) cams.disturb(cams.room(), 1);
}

// between attacks: a face at the window, a giggle, one ring of the phone, a face on the feed, the music box
void Game::updateScares(float dt) {
  if (night.hour() < 1) return;
  scareT -= dt;
  if (scareT > 0) return;
  scareT = 40 + frand() * 50;
  auto side = []() { return frand() < 0.5f ? -0.8f : 0.8f; };
  int order[5] = {0, 1, 2, 3, 4};
  for (int i = 4; i > 0; i--) std::swap(order[i], order[std::min(i, (int)(frand() * (i + 1)))]);
  for (int k = 0; k < 5; k++) {
    switch (order[k]) {
      case 0:
        if (cams.up || office.blindsDown() || director->mint.room == R_WINDOW || view.yaw < 0.12f || view.yaw > 0.95f) break;
        office.flashWindowFace(0.22f);
        return;
      case 1: audio.giggle(side()); return;
      case 2:
        if (call.on || callT > 0) break;
        audio.ringOnce();
        return;
      case 3:
        if (!cams.viewing() || faults.down(F_CAMS)) break;
        camUI.flashGlitch(); cams.disturb(cams.room(), 1);
        return;
      case 4: audio.snippet(side() * 0.5f); return;
    }
  }
}

void Game::stopCall() {
  if (call.player) call.player->stop();
  call = Call(); callT = -1; callBox.hide(); voice.boost = 0;
}
void Game::updateCall(float dt) {
  if (callT > 0) {
    callT -= dt;
    if (callT <= 0) {
      audio.ring(2);
      char key[8];
      snprintf(key, sizeof key, "%d", nightNo);
      const Voicemail* vm = voicemailFor(key);
      call = Call();
      if (vm) { call.on = true; call.vm = vm; call.t = -4.6f; }
    }
    return;
  }
  if (!call.on) return;
  call.t += dt;
  if (!call.started && call.t >= 0) { call.started = true; call.player = audio.playVoice(call.vm->file); }
  if (call.t < 0) return;
  voice.boost = state == G_NIGHT ? VOICE_BOOST : 0;  // they know his voice
  float el = call.player ? call.player->elapsed() : call.t;
  if (el > call.vm->duration + 0.3f) { stopCall(); return; }
  const VmLine* line = nullptr;
  for (auto& l : call.vm->lines) if (el >= l.start) line = &l;
  if (line) callBox.show(line->text, (el - line->start) / std::max(0.3f, line->end - line->start));
  else callBox.showBetween();
}

// what got you, and what to do about it next time (shown on the game-over screen)
std::string Game::tipFor(AgentId id) const {
  if (finale.on || night.state == NS_POWEROUT) return "The power ran out. Shut doors, lights, the blinds, the tablet and every bang on a shutter all drain it.";
  switch (id) {
    case A_PARFAIT: return "Parfait slipped in while you were on the cameras. When you hear her humming at a door, shut it: she gives up after a few seconds.";
    case A_MINT:
      return director->mint.room == R_WINDOW
                 ? "Mint came in through the window. When you hear knocking on the glass, roll the blinds down (\xc3\x97)."
                 : "Mint ran out of patience. Keep checking on her on CAM 3, or shut the left door when you hear her coming (her bangs cost power).";
    case A_YUZU: return "Yuzu caught you. The moment you hear her skates, press L (it works from the tablet too). Her wheels spin when she's about to go.";
    default: return "Goma got in. Flash the right hall light (\xe2\x97\x8b) with the door open. A shut door only keeps her waiting.";
  }
}

void Game::startJump(AgentId id) {
  if (jump.on || !chars[id] || night.state == NS_WON) return;
  deathTip = tipFor(id);
  jump = Jump(); jump.on = true; jump.id = id;
  night.state = NS_LOST;
  cams.up = false; cams.anim = 0;
  office.hallOn[0] = office.hallOn[1] = false;
  stopCall();
  Character& ch = *chars[id];
  ch.setVariant("lunge"); ch.scream_ = 1; ch.glow = 1.6f; ch.visible = true;
  view.shake = 1.4f;
  hud.setVisible(false);
  audio.stopMusic(); audio.setCamStatic(false); audio.scream();
  clipCard.hide();
  if (id == A_MINT && director->mint.room == R_WINDOW) audio.glass();
}

void Game::updateJump(float dt) {
  if (!jump.on) return;
  jump.t += dt;
  Character& ch = *chars[jump.id];
  if (jump.preview && jump.t > 1.7f) {
    auto done = jump.done;
    ch.scream_ = 0; ch.glow = 1; ch.setVariant("");
    placed[jump.id].clear(); jump = Jump(); office.power = 1;
    if (done) done();
    return;
  }
  float k = std::min(1.0f, jump.t / 0.26f);
  V3 fwd = quatRotate(view.quat, V3(0, 0, -1));
  fwd.y = 0;
  fwd = normalize(fwd);
  float d = 1.35f - 0.98f * (1 - std::pow(1 - k, 3.0f)) + std::sin(jump.t * 38) * 0.012f * k;
  float eyeY = (ch.eyeL.y + ch.eyeR.y) / 2 + ch.lift;
  ch.setRoot(V3(view.pos.x + fwd.x * d, view.pos.y - eyeY + 0.03f, view.pos.z + fwd.z * d), std::atan2(-fwd.x, -fwd.z));
  ch.scream_ = 1;
  if (overT < 0) view.shake = std::max(view.shake, 0.9f);
  office.power = overT < 0 ? (frand() < 0.5f ? 0.15f : 1) : 0;
  gfx.fx.flash = jump.t < 0.08f ? 0.5f : 0;
  if (jump.t > 1.5f && overT < 0 && !jump.preview) { overT = 0; audio.staticBurst(); audio.stopAmbience(); }
}

void Game::winNight() {
  endShown = true; finale = Finale(); state = G_END;
  stopCall(); cams.up = false; clipCard.hide();
  audio.stopMusic(); audio.stopAmbience(); audio.chime();
  if (nightNo < 5) save.night = std::max(save.night, nightNo + 1);
  if (nightNo == 5) save.beat5 = true;
  if (nightNo == 6) save.beat6 = true;
  bool goodbye = nightNo == 6 && heartHeld;
  if (goodbye) save.trueEnd = true;
  hud.heart(false);
  if (nightNo == 7) {
    save.beatCustom = true;
    bool all = true;
    for (int i = 0; i < A_COUNT; i++) if (customLevels[i] != 20) all = false;
    if (all) save.beatMax = true;
  }
  writeSave(save);
  hud.setVisible(false);
  char stats[128];
  snprintf(stats, sizeof stats, "power left %d%%  \xc2\xb7  %d %s%s", (int)std::max(0.0f, std::ceil(night.power)), saves, saves == 1 ? "save" : "saves",
           goodbye ? "  \xc2\xb7  a new voicemail is waiting in Extras" : "");
  int n = nightNo;
  std::function<void()> next;
  if (n < 5 || (n == 5 && save.beat5)) next = [this, n]() { startNight(n + 1); };
  // the first time you beat Nights 1-5, a memory from the café's past plays before the buttons; the fifth heart at 6 AM
  // on Night 6 plays the last one, every time
  int mem = goodbye ? 6 : n <= 5 && !has(save.memories, n) ? n : 0;
  std::function<void(std::function<void()>)> before;
  if (mem)
    before = [this, mem](std::function<void()> done) {
      showMemory(mem, [this, mem, done]() {
        if (!has(save.memories, mem)) save.memories.push_back(mem);
        writeSave(save);
        done();
      });
    };
  menus.win(n, next, [this]() { showTitle(); }, stats, before);
}

bool Game::pauseGame() {
  if (!(state == G_NIGHT && live())) return false;
  state = G_PAUSED; clipCard.hide();
  audio.pauseAll(true);
  menus.pause([this]() { state = G_NIGHT; audio.pauseAll(false); menus.hide(); }, [this]() { audio.pauseAll(false); showTitle(); });
  return true;
}

// ======================================================================== the paper trail
// a paper (or the heart) under a tap, on the camera feed (its room only) or on the desk; tapX < 0: the one in the picture
int Game::pickClip(float tapX, float tapY) {
  if (state != G_NIGHT || !live()) return -1;
  if (cams.viewing()) {
    if (faults.down(F_CAMS)) return -1;
    return lore.pick(cams.camera(t), cams.room(), tapX, tapY, gfx.fx.warp);
  }
  if (cams.up || cams.anim > 0) return -1;
  return lore.pick(view.camera(), R_OFFICE, tapX, tapY, 0);
}

void Game::collect(int i) {
  if (i == HEART) {
    if (heartHeld) return;
    heartHeld = true; save.heart = true; writeSave(save);
    lore.take(HEART); audio.paper(); audio.snippet(0);
    clipCard.show(HEART, 0, 0, 14, false);
    hud.heart(true); hud.toast("THE FIFTH TIN HEART \xc2\xb7 hold on to it until 6 AM", 5);
    return;
  }
  if (has(save.lore, i)) return;
  save.lore.push_back(i); writeSave(save);
  lore.take(i); audio.paper();
  clipCard.show(i, lore.mainFound(save.lore), lore.mainPapers, i == lore.secret ? 22 : 18, i == lore.secret);
  // Hana's last page, read on Night 6: somewhere in the dining hall, a music box plays a few notes
  if (i == Lore::LAST_PAGE && lore.heartOut(nightNo, save.lore, heartHeld)) { lore.showHeart(true); heartTuneT = 2.5f; }
}

// ======================================================================== the cast on the map
// which room spot each one actually stands on, so two never share one (the jingle can pull Parfait into anyone's room)
void Game::freeSpot(AgentId id, Room room, int want, int& spot, float& ox, float& oz) const {
  int n = (int)spots(room).size();
  auto taken = [&](int i) {
    for (int o = 0; o < A_COUNT; o++) if (o != id && standRoom[o] == room && standSpot[o] == i) return true;
    return false;
  };
  int first = std::min(want, n - 1);
  ox = oz = 0;
  if (!taken(first)) { spot = first; return; }
  for (int i = 0; i < n; i++) if (!taken(i)) { spot = i; return; }
  // (1.0.6) every spot taken: the extra one stands a little further off (at a door or the window: away from the
  // office, never in it)
  spot = first;
  if (room == R_WESTDOOR) { ox = -0.45f; oz = 0.35f; }
  else if (room == R_EASTDOOR) { ox = 0.45f; oz = 0.35f; }
  else if (room == R_WINDOW) oz = -0.7f;
  else ox = 0.7f;
}

// put the cast where the AI says: they walk there (Mover), idle in character, Yuzu's sprint follows the AI
void Game::syncCast(float dt, Room watched) {
  if (viewer >= 0) {
    // Extras > The Cast: she stands on the stage, turning slowly, looking at the camera
    static const Motion VIEW_IDLE[A_COUNT] = {M_SWAY, M_TAP, M_ROCK, M_PEEK};
    for (int i = 0; i < A_COUNT; i++) {
      Character* ch = chars[i];
      if (!ch) continue;
      if (i != viewer || (jump.on && jump.id != i)) { ch->visible = false; placed[i] = "hidden"; continue; }
      if (jump.on) { ch->visible = true; continue; }
      if (placed[i] != "viewer") { ch->setVariant(""); ch->place(0.8f, -9.45f, 0, 0.55f); placed[i] = "viewer"; }
      ch->visible = true;
      ch->setRoot(ch->rootPos, viewerYaw);
      ch->hasLook = true; ch->lookTarget = V3(0.2f, 1.55f, -5.95f); ch->lookSpeed = 0.6f;
      ch->motion = VIEW_IDLE[i]; ch->moveSpeed = 0;
    }
    // the fifth seat: Walter, once you've met him
    if (viewer == 4 && walter.ready() && !jump.on) {
      if (!walter.visible()) {
        walter.lift = 0; walter.eyes = 1; walter.glow = 0.8f; walter.cover = 0.82f; walter.lookYaw = 0; walter.lookPitch = -0.1f;
        walter.place(0.8f, -9.45f, viewerYaw, GP_STAND, 0.55f);
        walter.show(true);
      }
      walter.c->nodes[0].quat = quatEuler(0, viewerYaw, 0, "XYZ");
    } else if (walter.visible()) walter.show(false);
    return;
  }
  std::fill(mover.crowded, mover.crowded + R_COUNT, false);
  bool seen[R_COUNT + 1] = {};
  for (int i = 0; i < A_COUNT; i++) { Room r = director->agent((AgentId)i).room; if (seen[r]) mover.crowded[r] = true; seen[r] = true; }
  mover.lit = office.hallOn[S_RIGHT] && !office.isFailing();
  for (int i = 0; i < A_COUNT; i++) {
    AgentId id = (AgentId)i;
    Agent& ag = director->agent(id);
    Character* ch = chars[i];
    if (!ch) continue;
    if (finale.on) { if (id != A_PARFAIT) ch->visible = false; mover.reset(id); continue; }
    if (jump.on) { ch->visible = id == jump.id && overT < 1.2f; mover.reset(id); continue; }
    if (ag.room == R_OFFICE) { ch->visible = false; placed[i] = "office"; standRoom[i] = R_COUNT; standSpot[i] = -1; mover.reset(id); continue; }
    ch->visible = true;
    if (ag.hasPos) { mover.sprint(id, *ch, ag.px, ag.pz, ag.pyaw); placed[i] = "sprint"; standRoom[i] = R_COUNT; standSpot[i] = -1; continue; }
    std::string key = ag.placeKey();
    // (1.0.6) queueing at a door: when the one in front goes, the next steps up to the shutter (whoever's still at the
    // door is always the one the hall light shows)
    if ((ag.room == R_WESTDOOR || ag.room == R_EASTDOOR) && standRoom[i] == ag.room && standSpot[i] > 0) {
      bool frontFree = true;
      for (int o = 0; o < A_COUNT; o++) if (o != i && standRoom[o] == ag.room && standSpot[o] == 0) frontFree = false;
      if (frontFree) placed[i].clear();
    }
    if (placed[i] != key) {
      placed[i] = key;
      Room room = ag.room;
      int si;
      float ox, oz;
      freeSpot(id, room, ag.spot, si, ox, oz);
      const Spot& sp = spots(room)[si];
      standRoom[i] = room; standSpot[i] = si;
      // (her own pose at the door only on the front spot: the ones queueing behind stand where they're put)
      float nx = 0, nz = 0;
      if (si == 0 && ox == 0 && oz == 0) nudge(id, room, nx, nz);
      float tt = mover.goTo(id, *ch, MoveTarget{room, sp.x + nx + ox, sp.z + nz + oz, spotYaw(room, sp), sp.y, ag.variant, si});
      // at a door or the window the AI waits until she's actually there
      if (tt > 0 && (room == R_WESTDOOR || room == R_EASTDOOR || room == R_WINDOW)) ag.hold(tt + 0.4f);
    }
    mover.update(id, *ch, dt, watched);
  }
}

// ======================================================================== input
// taps: a touch that lets go without dragging
void Game::taps(const Input& in) {
  bool touching = in.touches > 0;
  tapX = tapY = -1;
  if (touching && !touchWas) { touchX0 = in.tx[0]; touchY0 = in.ty[0]; touchMoved = false; }
  if (touching && (std::fabs(in.tx[0] - touchX0) > 10 || std::fabs(in.ty[0] - touchY0) > 10)) touchMoved = true;
  if (!touching && touchWas && !touchMoved) { tapX = touchX0; tapY = touchY0; }
  touchWas = touching;
}

void Game::handleInput(const Input& in) {
  taps(in);

  if (splash.active) {
    if (in.pressed || tapX >= 0) splash.skip();
    return;
  }
  if (controlsOpen) {  // How to Play > CONTROLS: any button or a tap goes back
    if (in.pressed || tapX >= 0) { controlsOpen = false; audio.click(); }
    return;
  }
  if (menus.open()) { menus.input(in, tapX, tapY); return; }
  if (state != G_NIGHT) return;
  if (in.pressed & B_START) { pauseGame(); return; }
  if ((in.pressed & B_SELECT) && call.on) { audio.click(); stopCall(); }
  if (tapX >= 0 && clipCard.hit(tapX, tapY)) { clipCard.hide(); return; }
  if (tapX >= 0 && callBox.hitMute(tapX, tapY)) { audio.click(); stopCall(); return; }
  if (tapX >= 0) { int c = pickClip(tapX, tapY); if (c >= 0) { collect(c); return; } }
  if (in.pressed & B_DOWN) {
    if (clipCard.open()) clipCard.hide();
    else { int c = pickClip(-1, -1); if (c >= 0) collect(c); }
  }
  if (in.pressed & B_L) toggleDoor(S_LEFT);
  if (in.pressed & B_R) toggleDoor(S_RIGHT);
  if (in.pressed & B_SQUARE) toggleLight(S_LEFT);
  if (in.pressed & B_CIRCLE) toggleLight(S_RIGHT);
  if (in.pressed & B_UP) pressReset();
  if (cams.up) {
    if (in.pressed & B_TRIANGLE) toggleCams();
    else if (in.pressed & B_CROSS) playPA();
    if (in.pressed & B_LEFT) selectCam(cams.current - 1);
    if (in.pressed & B_RIGHT) selectCam(cams.current + 1);
    // a flick of the stick changes camera too
    if (stickArm == 0 && std::fabs(in.lx) > 0.6f) { selectCam(cams.current + (in.lx > 0 ? 1 : -1)); stickArm = 1; }
    if (std::fabs(in.lx) < 0.3f) stickArm = 0;
    if (tapX >= 0 && cams.viewing()) {
      int c = camUI.hitCam(tapX, tapY);
      if (c >= 0) selectCam(c);
      else if (camUI.hitPA(tapX, tapY)) playPA();
      else if (camUI.hitBar(tapX, tapY)) toggleCams();
    }
  } else {
    if (in.pressed & B_TRIANGLE) toggleCams();
    if (in.pressed & B_CROSS) toggleBlinds();
    if (tapX >= 0 && camUI.hitBar(tapX, tapY)) toggleCams();
  }
}

// ======================================================================== the frame (main.ts frame())
void Game::frame(float dt, const Input& in) {
  perfT0 = plat::now();
  worstDt = std::max(worstDt, dt);
  dt = std::min(dt, 0.1f);
  t += dt;
  if (!loaded) {
    // (1.0.5) still loading, behind the start-up screens: a piece each frame (on the Vita, as many as fit in about
    // 12 ms, so the screens stay smooth; a shader compiling the first time takes longer on its own)
#ifdef __vita__
    double until = plat::now() + 0.012;
    while (!loadStep() && plat::now() < until) {}
#else
    loadStep();
#endif
    splash.tick(dt);
    render(dt);
    return;
  }
  loadedT += dt;
  // (1.0.6) the fifth heart's reminder only while a night's actually on: not over the pause menu, a game over, the
  // blackout or the jumpscare, and never left behind on the title or in the options
  hud.heart(heartHeld && state == G_NIGHT && !memory.running() && !jump.on && overT < 0 && !office.isFailing());
  if (memory.running()) {  // a memory plays over everything and the game waits (like the browser game's frame loop)
    taps(in);
    memory.frame(dt, in, tapX, tapY);
    audio.update(dt);
    render(dt);
    return;
  }
  handleInput(in);
  card.tick(dt);
  splash.tick(dt);
  if (state == G_PAUSED) { render(dt); return; }
  if (state == G_SECRET) { updateCrash(dt); return; }

  if (state == G_NIGHT && castReady && !jump.on) {
    if (holdT > 0) holdT -= dt;  // the night card
    else {
      int extras = (int)office.doorClosed(0) + office.doorClosed(1) + office.hallOn[0] + office.hallOn[1] + (cams.up ? 1 : 0) + (office.blindsClosed ? 1 : 0);
      night.update(dt, extras);
      if (night.state == NS_RUNNING) {
        WorldView w;
        w.camsUp = cams.up;
        w.camRoom = cams.viewing() && !faults.down(F_CAMS) ? cams.room() : R_COUNT;
        w.door = [this](Side s) { return office.doorClosed(s); };
        w.light = [this](Side s) { return office.hallOn[s]; };
        w.blinds = [this]() { return office.blindsDown(); };
        w.hour = night.hour();
        if (!aiFrozen) director->update(dt, w, events);
        updateCall(dt);
        updateFaults(dt);
        updateScares(dt);
        updateWalter(dt);
        // Parfait hums her song while she's at one of your doors
        const Parfait& pf = director->parfait;
        humT -= dt;
        if ((pf.room == R_WESTDOOR || pf.room == R_EASTDOOR) && pf.arriveT <= 0 && humT <= 0) { humT = 3.4f + frand(); audio.hum(pf.room == R_WESTDOOR ? -0.85f : 0.85f); }
        paCD = std::max(0.0f, paCD - dt);
      }
      if (night.state == NS_POWEROUT && !office.isFailing()) {
        office.powerOut(); hud.setVisible(false); hud.alert("", 0); cams.up = false; stopCall(); audio.powerDown(); audio.powerCut(); audio.setCamStatic(false);
        faults = Faults(false); office.setFault(-1, false);
      }
      // the finale: Parfait performs in the dark doorway to her music box, then comes for you (unless 6 AM saves you)
      if (night.state == NS_POWEROUT && office.isDead()) {
        if (!finale.on) { finale = Finale(); finale.on = true; finale.at = 9 + frand() * 12; }
        finale.t += dt;
        if (finale.stage == 0 && finale.t > 2.5f) {
          finale.stage = 1;
          Character& p = *chars[A_PARFAIT];
          p.setVariant("sing"); p.place(-2.55f, -1.0f, PI / 2); p.visible = true; p.glow = 1.3f;
          p.hasLook = true; p.lookTarget = view.pos; p.lookSpeed = 0.5f; p.motion = M_SWAY;
          audio.musicBox(0.55f);
        }
        if (finale.stage == 1 && finale.t > finale.at) { finale.stage = 2; startJump(A_PARFAIT); }
      }
      if (night.state == NS_WON && !endShown) winNight();
    }
  }
  updateJump(dt);
  if (overT >= 0) {
    overT += dt;
    gfx.fx.staticAmt = std::min(1.0f, overT * 3);
    if (overT > 0.9f && !endShown) {
      endShown = true; state = G_END;
      int n = nightNo;
      menus.gameOver(n, [this, n]() { startNight(n); }, [this]() { showTitle(); }, deathTip);
    }
  }
  if (state == G_MENU && call.on) updateCall(dt);
  if (castReady && refChar.empty()) {
    // the title screen's stage camera counts as watched
    Room watched = state == G_MENU ? R_STAGE : cams.viewing() && !faults.down(F_CAMS) ? cams.room() : R_COUNT;
    syncCast(dt, watched);
    // life on the feeds: stares
    if ((state == G_NIGHT || (state == G_MENU && viewer < 0)) && !jump.on && !finale.on) {
      std::vector<LifeCast> lc;
      for (int i = 0; i < A_COUNT; i++) {
        Agent& ag = director->agent((AgentId)i);
        lc.push_back({(AgentId)i, chars[i], ag.placeKey(), ag.room, ag.room != R_OFFICE && !ag.hasPos});
      }
      life.update(dt, lc, watched, view.pos);
    }
  }
  // sound follows the office
  if (state == G_NIGHT && !jump.on) {
    audio.setFan(office.fanLevel());
    for (int s = 0; s < 2; s++) audio.setBuzz(s, office.hallOn[s] && !office.isFailing());
    audio.setCamStatic(cams.viewing());
    audio.tick(dt);
  }
  audio.update(dt);
  if (state == G_NIGHT) clipCard.tick(dt);
  if (heartTuneT > 0) { heartTuneT -= dt; if (heartTuneT <= 0 && state == G_NIGHT) audio.snippet(roomPan(R_DINING)); }
  lore.update(dt);
  cams.update(dt);
  view.update(dt, t, in, state == G_NIGHT && cams.anim <= 0 && !cams.up && !menus.open());
  office.clockHours = night.state == NS_POWEROUT || office.isFailing() ? -1 : std::min(6.0f, night.time / night.cfg.hourSeconds);
  office.update(dt, t);
  for (Entity& e : scene.entities) e.update();
  // the cast: whoever the last frame's camera could see is animated every other frame (30 times a second, like the
  // animatronics they are; a jumpscare every frame), the rest every 4th frame (in turn, with the time they're owed,
  // which keeps their spring bones close to where they are); the renderer catches up anyone a new view finds in
  // between (CastRenderer::draw)
  double pa0 = plat::now();
  animFrame++;
#ifndef __vita__
  static const bool animAll = getenv("TINHEART_ANIMALL") != nullptr;  // test build: everyone every frame
#else
  const bool animAll = false;
#endif
  for (size_t i = 0; i < cast.chars.size(); i++) {
    Character& c = cast.chars[i];
    if (!c.visible || c.ghost) continue;
    c.lagDt += dt;
    c.onScreen = gfx.sawLast(c.nodes[0].pos);
    if (animAll || jump.on || (animFrame + i) % (c.onScreen ? 2 : 4) == 0) { animJobs.push_back({&c, std::min(c.lagDt, 0.1f)}); c.lagDt = 0; }
  }
  if (!animJobs.empty()) { animBusy = true; plat::workerStart(&Game::runAnim, this); }  // on the helper thread
  if (walter.visible()) walter.update(dt);
  perfAcc[0] += (pa0 - perfT0) * 1000;
  render(dt);
  finishAnim();
}

void Game::runAnim(void* p) {
  Game* g = (Game*)p;
#ifdef __vita__
  static bool seeded = false;  // the helper thread has its own rand() (newlib's per-thread state): seed it once
  if (!seeded) { std::srand((unsigned)(plat::now() * 1000003.0)); seeded = true; }
#endif
  double t0 = plat::now();
  for (auto& j : g->animJobs) j.first->update(j.second);
  g->animMs = (plat::now() - t0) * 1000;
}

void Game::finishAnim() {
  if (!animBusy) return;
  plat::workerWait();
  animBusy = false;
  animJobs.clear();
  perfAcc[1] += animMs;
}

void Game::render(float dt) {
  if (!loaded) {  // the start-up screens and the clock, nothing else is ready yet
    glBindFramebuffer(GL_FRAMEBUFFER, plat::screenFramebuffer());
    glViewport(0, 0, plat::SCREEN_W, plat::SCREEN_H);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    ui.begin();
    splash.draw(ui);
    drawLoadClock(ui, 1);
    ui.end();
    return;
  }
  if (memory.running()) {
    glBindFramebuffer(GL_FRAMEBUFFER, plat::screenFramebuffer());
    glViewport(0, 0, plat::SCREEN_W, plat::SCREEN_H);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    ui.begin();
    memory.render(ui);
    ui.end();
    fpsN++; fpsT += dt;
    if (fpsT >= 2) { fps = fpsN / fpsT; fpsN = 0; fpsT = 0; }
    return;
  }
  gfx.power = office.power;
  if (!refChar.empty()) {
    // steady office lights, like tools/export/export_cast.py's reference frames
    for (auto& l : scene.lights) {
      if (l.name == "bulb") l.intensity = 5.2f;
      else if (l.name == "lamp") l.intensity = 1.4f;
      else if (l.name == "screen") l.intensity = 0.5f;
      else if (l.name == "ambient") l.intensity = 1.0f;
      else if (l.name == "hall_left" || l.name == "hall_right") l.intensity = 0;
    }
    CamSystem::officeFx(gfx.fx);
    gfx.fx.grain = 0;
    CameraView rc;
    rc.world = cameraLookAt(V3(0, 1.2f, 0.1f), V3(0, 1.3f, -1.9f));
    rc.fov = 40;
    gfx.render(scene, rc, 0, false);
  } else if (dbgOn) { CamSystem::officeFx(gfx.fx); gfx.render(scene, dbgCam, t, false); }
  else if (state == G_SECRET) {
    if (crash.t < 0.4f) { CamSystem::fx(gfx.fx, 1); gfx.render(scene, view.camera(), t, false); }
    else {
      // hat brim to tie, on a dying feed; then black
      V3 h = walter.headPos();
      CameraView wc;
      wc.world = cameraLookAt(V3(h.x, h.y - 0.01f, h.z + 0.55f), V3(h.x, h.y - 0.05f, h.z));
      wc.fov = 26; wc.nearZ = 0.05f; wc.farZ = 30;
      if (crash.t < 3.3f) { CamSystem::fx(gfx.fx, 0.1f + frand() * 0.14f + (frand() < 0.06f ? 0.5f : 0)); gfx.fx.tint = V3(0.82f, 0.88f, 1); }
      else { CamSystem::fx(gfx.fx, 0); gfx.fx.vignette = 1; gfx.fx.tint = V3(0, 0, 0); }
      gfx.render(scene, wc, t, false);
    }
  } else if (state == G_MENU && jump.on) { CamSystem::officeFx(gfx.fx); gfx.render(scene, view.camera(), t, false); }
  else if (state == G_MENU && viewer >= 0) {
    // Extras > The Cast: she turns slowly on the stage under a soft vignette
    viewerYaw += dt * 0.45f;
    CamSystem::officeFx(gfx.fx); gfx.fx.vignette = 0.7f; gfx.fx.grain = 0.08f;
    CameraView vc;
    vc.world = cameraLookAt(V3(0.2f, 1.55f, -5.95f), V3(0.2f, 1.35f, -9.45f));
    vc.fov = 36; vc.farZ = 30;
    gfx.render(scene, vc, t, false);
  } else if (state == G_MENU) {
    // title background: the show stage on a flickering camera
    CamSystem::fx(gfx.fx, 0.12f + (frand() < 0.04f ? 0.5f : 0));
    gfx.render(scene, cams.cameraOf(0, t), t, true);
  } else if (cams.viewing() && !jump.on) {
    CamSystem::fx(gfx.fx, faults.down(F_CAMS) ? 1 : cams.staticAmount());
    gfx.render(scene, cams.camera(t), t, true);
  } else {
    if (overT < 0) CamSystem::officeFx(gfx.fx);
    gfx.render(scene, view.camera(), t, false);
  }

  double pu0 = plat::now();
  ui.begin();
  if (refChar.empty()) {
    hud.update(night);
    if (state != G_PAUSED) hud.tick(dt);
    hud.draw(ui, t);
    CamMapUI::Info info;
    info.paCooldown = paCD;
    info.camsDown = faults.down(F_CAMS);
    const Mint& mint = director->mint;
    info.hasPatience = cams.room() == R_RECEPTION && mint.room == R_RECEPTION && mint.ai > 0;
    info.patience = mint.patience;
    camUI.draw(ui, cams.anim, cams.viewing() && !jump.on && state == G_NIGHT, cams.current, t, live() && !office.isFailing() && holdT <= 0, info,
               state == G_PAUSED ? 0 : dt);
    callBox.setTablet(cams.viewing() && state == G_NIGHT);
    menus.draw(ui, dt);
    card.draw(ui);
    callBox.draw(ui);
    clipCard.draw(ui);
    if (state == G_SECRET && crash.t >= 0.4f && crash.t < 3.3f) {
      // .walter-line: "IS IT CLOSING TIME YET?" over his face, spaced out, with a red/blue split, shaking
      const char* line = "IS IT CLOSING TIME YET?";
      const float U = Ui::U, sp = 0.12f * 17 * U;
      float wsum = 0;
      std::vector<std::string> chs;
      for (const char* q = line; *q; q++) { chs.push_back(std::string(1, *q)); wsum += ui.width(FS_BIG, chs.back()) + sp; }
      wsum -= sp;
      int step = (int)(t / 0.055f) % 2;  // walter-shake: 0.11 s in two steps
      float jx = step ? 0.8f * U : -0.6f * U, jy = step ? -0.5f * U : 0.4f * U;
      float x = Ui::X0 + Ui::W / 2 - wsum / 2 + jx, y = Ui::H - 22 * U - ui.px(FS_BIG) + jy;
      for (const std::string& ch : chs) {
        ui.text(FS_BIG, x + U, y, ch, V3(1, 60 / 255.0f, 90 / 255.0f), 0.6f, AL_LEFT, false);
        ui.text(FS_BIG, x - U, y, ch, V3(60 / 255.0f, 200 / 255.0f, 1), 0.5f, AL_LEFT, false);
        ui.text(FS_BIG, x, y, ch, rgb(0xf2ecff), 1, AL_LEFT, false);
        x += ui.width(FS_BIG, ch) + sp;
      }
    }
    if (controlsOpen) drawControls(ui);
    splash.draw(ui);
    if (loadedT < 0.4f) drawLoadClock(ui, 1 - loadedT / 0.4f);
  }
  if (gfx.broken) ui.text(FS_MID, 480, 250, "shader problem: see ux0:data/tinheart/log.txt", V3(1, 1, 1), 1, AL_CENTER);
  if (save.settings.fps) {
    char b[32];
    snprintf(b, sizeof b, "%.0f fps", fps);
    ui.text(FS_TINY, 8, 8, b, V3(0.62f, 0.91f, 0.69f));
  }
  if (save.settings.fps == 2) {  // Options > FPS counter > details: where each frame's time goes
    char m[160];
    const double* q = perfShow;
    snprintf(m, sizeof m, "game %.1f  anim %.1f  3d %.1f  post %.1f  ui %.1f  swap %.1f ms  %d draws  worst %.0f ms", q[0], q[1], q[2], q[3],
             q[4], q[5], gfx.drawsLastFrame, worstShow * 1000);
    ui.text(FS_TINY, 8, 30, m, V3(0.62f, 0.91f, 0.69f));
  }
  ui.end();
  perfAcc[2] += gfx.msScene; perfAcc[3] += gfx.msPost; perfAcc[4] += (plat::now() - pu0) * 1000; perfAcc[5] += perfSwap;
  fpsN++; fpsT += dt;
  if (fpsT >= 2) {
    fps = fpsN / fpsT;
    for (int k = 0; k < 6; k++) { perfShow[k] = perfAcc[k] / fpsN; perfAcc[k] = 0; }
    worstShow = worstDt; worstDt = 0;
    fpsN = 0; fpsT = 0;
  }
}

// ======================================================================== Walter (walter.h)
// is a world point inside a camera's picture (|ndc| under mx, my)?
static bool inPicture(const CameraView& cam, const V3& p, float mx, float my) {
  M4 vp = M4::perspective(cam.fov, (float)Renderer::LOW_W / Renderer::LOW_H, cam.nearZ, cam.farZ) * cam.world.rigidInverse();
  float x = vp.m[0] * p.x + vp.m[4] * p.y + vp.m[8] * p.z + vp.m[12], y = vp.m[1] * p.x + vp.m[5] * p.y + vp.m[9] * p.z + vp.m[13];
  float z = vp.m[2] * p.x + vp.m[6] * p.y + vp.m[10] * p.z + vp.m[14], w = vp.m[3] * p.x + vp.m[7] * p.y + vp.m[11] * p.z + vp.m[15];
  if (w <= 0) return false;
  return z / w < 1 && std::fabs(x / w) < mx && std::fabs(y / w) < my;
}

void Game::updateWalter(float dt) {
  if (!walterEv.active() || !walter.ready()) return;
  bool out = walter.visible();
  V3 head = walter.headPos();
  bool dining = cams.viewing() && cams.room() == R_DINING && !faults.down(F_CAMS);
  WalterInput w;
  w.hour = night.time / night.cfg.hourSeconds;
  w.live = live() && !office.isFailing();
  w.dining = dining;
  w.seenOnCam = out && dining && inPicture(cams.camera(t), head, 0.85f, 0.85f);
  w.tabletDown = !cams.up && cams.anim <= 0;
  w.tabletUp = cams.up;
  w.looking = out && !cams.up && inPicture(view.camera(), head, 0.5f, 0.75f);
  WalterCue cue = walterEv.update(dt, w);
  if (cue != WC_NONE) walterCue(cue);
  if (out && walterEv.stage == WS_TABLE && dining && frand() < dt * 0.6f) cams.disturb(R_DINING, 0.25f);
}

void Game::walterCue(WalterCue c) {
  if (!walter.ready()) return;
  if (c == WC_SIT) {
    // his chair at table four, facing the table; he turns his head up to the dining camera
    const float tx = -1.6f, tz = -6.25f, a = 4.2f;  // lore.ts TABLE_FOUR
    walter.lift = 0; walter.eyes = 2; walter.glow = 6; walter.cover = 0.96f; walter.lookYaw = 0.27f; walter.lookPitch = -0.22f;  // a pale shape on a dark feed
    walter.place(tx + std::cos(a) * 0.62f, tz + std::sin(a) * 0.62f, std::atan2(-std::cos(a), -std::sin(a)), GP_TABLE);
    walter.show(true); lore.walterHat(false);
  } else if (c == WC_LEAVE || c == WC_VANISH) {
    walter.show(false); lore.walterHat(true);
  } else if (c == WC_OFFICE) {
    // standing across your desk under the clock, head bowed, the brim over his face
    walter.lift = 0; walter.eyes = 0.6f; walter.glow = 0.55f; walter.cover = 0.82f; walter.lookYaw = 0; walter.lookPitch = 0;
    walter.place(0.05f, -1.86f, 0, GP_WAIT);
    walter.show(true); lore.walterHat(true);
  } else if (c == WC_RISE) {
    walter.lift = 1; walter.eyes = 3.2f;
    audio.staticBurst(0.9f); audio.dead();
  } else if (c == WC_CRASH) startCrash();
}

// tests: he sits down at table four right now
void Game::summonWalter() { if (live()) walterCue(walterEv.force()); }

// he looked up: the picture tears, his face on a dying feed, his line, then back to the title (the night is lost)
void Game::startCrash() {
  state = G_SECRET;
  crash = Crash(); crash.on = true;
  save.walter = true; writeSave(save);
  hud.setVisible(false); hud.alert("", 0); hud.message(""); clipCard.hide(); stopCall();
  cams.up = false; cams.anim = 0;
  audio.stopAmbience(); audio.stopMusic(); audio.setCamStatic(false);
  audio.staticBurst(0.45f);
}

void Game::updateCrash(float dt) {
  if (!crash.on || !walter.ready()) { showTitle(); return; }
  crash.t += dt;
  walter.update(dt);
  if (crash.t >= 0.4f && !crash.voiced) { crash.voiced = true; audio.playClip("voice/walter.ogg"); }
  audio.update(dt);
  if (crash.t >= 3.9f) { showTitle(); return; }
  render(dt);
}

// ======================================================================== test scripts
void Game::command(const std::string& k, const std::string& v) {
  if (k == "night") startNight(atoi(v.c_str()));
  else if (k == "title") { splash.active = false; showTitle(); }
  else if (k == "nocard") { card.stop(); holdT = 0; }
  else if (k == "ai") {  // ai=parfait,mint,yuzu,goma
    int a[4] = {0, 0, 0, 0};
    sscanf(v.c_str(), "%d,%d,%d,%d", &a[0], &a[1], &a[2], &a[3]);
    for (int i = 0; i < A_COUNT; i++) director->agent((AgentId)i).ai = a[i];
  } else if (k == "time") night.time = (float)atof(v.c_str());
  else if (k == "power") night.power = (float)atof(v.c_str());
  else if (k == "musictest") {  // the title's music box for this many minutes without drawing: how hard the mixer works
    if (!audio.ready) return;
    audio.musicBox(0.14f);
    for (int m = 1; m <= atoi(v.c_str()); m++) {
      auto c0 = std::chrono::steady_clock::now();
      for (int i = 0; i < 60 * 30; i++) audio.update(1.0f / 30);
      double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - c0).count();
      int dn = audio.debugNodes();
      plat::log("music minute %d: %.0f ms to mix it, %d sounds, %d nodes", m, ms, dn / 100000, dn % 100000);
    }
  }
  else if (k == "skip") {  // run the game this many seconds without drawing (30 steps a second)
    int n = (int)(atof(v.c_str()) * 30);
    Input none;
    for (int i = 0; i < n; i++) {
      if (state == G_NIGHT && castReady && !jump.on && holdT <= 0) {
        int extras = (int)office.doorClosed(0) + office.doorClosed(1) + office.hallOn[0] + office.hallOn[1] + (cams.up ? 1 : 0) + (office.blindsClosed ? 1 : 0);
        night.update(1.0f / 30, extras);
        if (night.state == NS_RUNNING) {
          WorldView w;
          w.camsUp = cams.up;
          w.camRoom = cams.viewing() && !faults.down(F_CAMS) ? cams.room() : R_COUNT;
          w.door = [this](Side s) { return office.doorClosed(s); };
          w.light = [this](Side s) { return office.hallOn[s]; };
          w.blinds = [this]() { return office.blindsDown(); };
          w.hour = night.hour();
          director->update(1.0f / 30, w, events);
          updateFaults(1.0f / 30);
          paCD = std::max(0.0f, paCD - 1.0f / 30);
        }
      } else if (holdT > 0) holdT -= 1.0f / 30;
      syncCast(1.0f / 30, cams.viewing() ? cams.room() : R_COUNT);
      office.update(1.0f / 30, t);
      cams.update(1.0f / 30);
      t += 1.0f / 30;
      if (jump.on) break;
    }
    plat::log("skip: night %d t=%.1f power=%.1f state=%d | parfait %s mint %s yuzu %s goma %s", nightNo, night.time, night.power, (int)night.state,
              director->parfait.placeKey().c_str(), director->mint.placeKey().c_str(), director->yuzu.placeKey().c_str(), director->goma.placeKey().c_str());
  } else if (k == "place") {  // place=mint,westDoor,0,variant: put one of them somewhere now
    char who[16] = {0}, room[16] = {0}, var[16] = {0};
    int spot = 0;
    sscanf(v.c_str(), "%15[^,],%15[^,],%d,%15s", who, room, &spot, var);
    for (int i = 0; i < A_COUNT; i++)
      if (!strcmp(AGENT_NAMES[i], who)) { Agent& a = director->agent((AgentId)i); a.room = roomByName(room); a.spot = spot; a.variant = var; }
  } else if (k == "jump") { for (int i = 0; i < A_COUNT; i++) if (v == AGENT_NAMES[i]) startJump((AgentId)i); }
  else if (k == "fault") { faults.enabled = true; faults.nextT = 0; }
  else if (k == "freeze") aiFrozen = v == "1";
  else if (k == "collect") collect(atoi(v.c_str()));  // collect=100: the fifth heart
  else if (k == "fan") plat::log("fan %.2f heart %d failing %d", office.fanLevel(), (int)hud.heartShown(), (int)office.isFailing());
  else if (k == "scare") scareT = 0;
  else if (k == "pa") playPA();
  else if (k == "win") night.time = night.cfg.hourSeconds * 6;
  else if (k == "fps") save.settings.fps = atoi(v.c_str());
  else if (k == "memory") { menus.hide(); showMemory(atoi(v.c_str()), [this]() { plat::log("memory over"); }); }
  else if (k == "memauto") memory.autoplay = v == "1";
  else if (k == "walter") summonWalter();
  else if (k == "cam3d") {  // cam3d=px,py,pz,tx,ty,tz,fov (empty: off)
    float a[7] = {0, 0, 0, 0, 0, -1, 60};
    dbgOn = sscanf(v.c_str(), "%f,%f,%f,%f,%f,%f,%f", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5], &a[6]) >= 6;
    dbgCam.world = cameraLookAt(V3(a[0], a[1], a[2]), V3(a[3], a[4], a[5])); dbgCam.fov = a[6]; dbgCam.nearZ = 0.05f; dbgCam.farZ = 40;
  } else if (k == "hidemenus") menus.hide();
  else if (k == "walterpose" && walter.ready()) {  // the browser comparison shots (tools: /tmp/walter/browser_walter.py)
    if (v == "stand") { walter.lift = 0; walter.eyes = 1; walter.glow = 0.8f; walter.cover = 0.82f; walter.lookYaw = 0; walter.lookPitch = -0.1f; walter.place(0.8f, -9.45f, 0, GP_STAND, 0.55f); }
    else if (v == "wait") { walter.lift = 0; walter.eyes = 0.6f; walter.glow = 0.55f; walter.cover = 0.82f; walter.lookYaw = 0; walter.lookPitch = 0; walter.place(0.05f, -1.86f, 0, GP_WAIT); }
    else if (v == "lifted") { walter.lift = 1; walter.eyes = 3.2f; }
    else if (v == "table") {
      const float a = 4.2f, tx = -1.6f, tz = -6.25f;
      walter.lift = 0; walter.eyes = 2; walter.glow = 6; walter.cover = 0.96f; walter.lookYaw = 0.27f; walter.lookPitch = -0.22f;
      walter.place(tx + std::cos(a) * 0.62f, tz + std::sin(a) * 0.62f, std::atan2(-std::cos(a), -std::sin(a)), GP_TABLE);
    }
    walter.show(true);
  }
  else if (k == "walterarm") { walterEv.arm(2, 0, 0); walterEv.at = (float)atof(v.c_str()); }  // he sits down at this hour tonight
  else if (k == "viewer") { viewer = atoi(v.c_str()); viewerYaw = 0; walter.show(false); }
  else if (k == "sfx") {  // play one sound (audio tests)
    if (v == "click") audio.click(); else if (v == "camSwitch") audio.camSwitch(); else if (v == "tabletUp") audio.tablet(true);
    else if (v == "tabletDown") audio.tablet(false); else if (v == "shutterDown") audio.shutter(0, true); else if (v == "shutterUp") audio.shutter(1, false);
    else if (v == "bang") audio.bang(0, false); else if (v == "bangHeavy") audio.bang(0, true); else if (v == "step") audio.step(-0.7f, 0.9f);
    else if (v == "scurry") audio.scurry(0.8f); else if (v == "skates") audio.skates(-0.7f, 3.4f); else if (v == "rev") audio.rev(-0.65f);
    else if (v == "powerDown") audio.powerDown(); else if (v == "scream") audio.scream(); else if (v == "staticBurst") audio.staticBurst();
    else if (v == "chime") audio.chime(); else if (v == "ring") audio.ring(1); else if (v == "jingle") audio.jingle(0);
    else if (v == "blinds") audio.blinds(true); else if (v == "paper") audio.paper(); else if (v == "hum") audio.hum(-0.85f);
    else if (v == "inside") audio.inside(); else if (v == "whimper") audio.whimper(0.85f); else if (v == "yelp") audio.yelp(0.85f);
    else if (v == "sadTune") audio.sadTune(-0.8f); else if (v == "hmph") audio.hmph(-0.8f); else if (v == "scratch") audio.scratch(0.85f);
    else if (v == "knock") audio.knock(); else if (v == "glass") audio.glass(); else if (v == "faultAlarm") audio.faultAlarm();
    else if (v == "breaker") audio.breaker(4); else if (v == "fixed") audio.fixed(); else if (v == "dead") audio.dead();
    else if (v == "giggle") audio.giggle(0.8f); else if (v == "ringOnce") audio.ringOnce(); else if (v == "snippet") audio.snippet(0);
    else if (v == "musicBox") audio.musicBox(0.5f); else if (v == "stopMusic") audio.stopMusic(); else if (v == "ambience") audio.startAmbience();
    else if (v == "stopAmbience") audio.stopAmbience(); else if (v == "voice") audio.playVoice("voice/night1.ogg");
  }
  else if (k == "log") {
    plat::log("state=%d night=%d t=%.1f power=%.1f usage=%d cams=%d anim=%.2f | parfait %s mint %s(p%.2f) yuzu %s(s%d) goma %s", (int)state, nightNo, night.time,
              night.power, night.usage, cams.up, cams.anim, director->parfait.placeKey().c_str(), director->mint.placeKey().c_str(), director->mint.patience,
              director->yuzu.placeKey().c_str(), director->yuzu.stage, director->goma.placeKey().c_str());
  }
}
