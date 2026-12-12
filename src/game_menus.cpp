// The title and every menu behind it (main.ts showTitle, ui/menu.ts, ui/extras.ts), with the Vita's buttons.
#include "game.h"
#include <cstdio>
#include <sstream>

namespace {
// both come from CMakeLists.txt (version.txt, and the GitHub workflow's repository address)
#ifndef TINHEART_VERSION
#define TINHEART_VERSION "dev"
#endif
#ifndef TINHEART_SOURCE_URL
#define TINHEART_SOURCE_URL ""
#endif
const char* VERSION = "vita " TINHEART_VERSION;
const float U = Ui::U, X0 = Ui::X0, W = Ui::W, H = Ui::H;
const char* NAMES[A_COUNT] = {"Parfait", "Mint", "Yuzu", "Goma"};
const char* BLURB[A_COUNT] = {"moves only while you watch the cams", "check her on CAM 3", "sprints down the west hall", "flash the east light"};
struct CastInfo { const char *name, *role, *rule, *bio; };
const CastInfo CAST_INFO[5] = {
    {"Parfait", "the idol \xc2\xb7 show stage",
     "Only moves while your tablet is up. She loves the caf\xc3\xa9 jingle: if she can hear it (two rooms away or closer), she goes and sings there.",
     "Built first, and Hana's favourite. Her heart plays when people clap. She still sings the closing song to the empty dining hall, and never gets past the same note."},
    {"Mint", "the head maid \xc2\xb7 reception",
     "Watch her on CAM 3 before her patience runs out. A shut door holds her, but she bangs on it. From Night 3 she knocks on the window.",
     "Keeps the house rules: every guest seated, served and waved goodbye. She sets table four every night and won't let anyone clear it."},
    {"Yuzu", "the skater \xc2\xb7 delivery lane", "Winds up in the lane, then sprints down the west hall. Bangs on the shutter hard.",
     "The fastest delivery on Maple Street. On the night of the storm, Hana told her to wait at the back door. Nobody ever told her she could stop."},
    {"Goma", "the stagehand \xc2\xb7 dressing room",
     "Creeps up the east hall in the dark. Only the light scares her off, through the open door. Play the jingle in the east hall and she runs back to her room.",
     "Shy, and the only one who seems to know something is wrong. She was backstage when the lights went out. She hides from them now."},
    {"Walter Pryce", "table four \xc2\xb7 every night",
     "Some nights he sits at table four after 2 AM. Catch him on CAM 2 and he's across your desk when the tablet comes down. Don't stare.",
     "The caf\xc3\xa9's best regular since opening day, a thousand parfaits in. Missing since October 1999. He's waiting for the closing song to end, so he can go home."},
};
struct Challenge { const char *name, *blurb; int levels[A_COUNT]; };
const Challenge CHALLENGES[5] = {
    {"Encore", "Parfait alone, at full power", {20, 0, 0, 0}},
    {"Rush Hour", "Yuzu and Goma, both doors", {0, 0, 20, 20}},
    {"Head Maid", "Mint has no patience left", {5, 20, 5, 5}},
    {"Lights Out", "Goma in the dark", {10, 10, 10, 20}},
    {"Last Customer", "everyone on 20", {20, 20, 20, 20}},
};
const char* MEMORY_TITLES[6] = {"March 1996 \xc2\xb7 opening night", "May 1998 \xc2\xb7 the dinner rush", "October 1999 \xc2\xb7 the storm",
                                "November 1999 \xc2\xb7 the last day", "Closing time \xc2\xb7 tonight", "6:00 AM \xc2\xb7 goodbye"};
int challengeFor(const int lv[A_COUNT]) {
  for (int c = 0; c < 5; c++) {
    bool all = true;
    for (int i = 0; i < A_COUNT; i++) if (CHALLENGES[c].levels[i] != lv[i]) all = false;
    if (all) return c;
  }
  return -1;
}
// a block of text lines; "#" starts a heading (pink, upper case), *spans* are bright
void richText(Ui& ui, float x, float y, float w, int size, float lh, const std::vector<std::string>& lines, V3 color, bool center = false) {
  for (const std::string& raw : lines) {
    if (!raw.empty() && raw[0] == '#') {
      std::string h = raw.substr(1);
      for (char& c : h) c = (char)toupper(c);
      y += 4.5f * U;
      ui.text(FS_SMALL, center ? x + w / 2 : x, y, h, rgb(0xf4a6bb), 1, center ? AL_CENTER : AL_LEFT);
      y += 22 + 1 * U;
      continue;
    }
    // words with their brightness
    std::vector<std::pair<std::string, bool>> words;
    bool bright = false;
    std::string cur;
    auto flush = [&]() { if (!cur.empty()) { words.push_back({cur, bright}); cur.clear(); } };
    for (char c : raw) {
      if (c == '*') { flush(); bright = !bright; }
      else if (c == ' ') flush();
      else cur += c;
    }
    flush();
    if (words.empty()) { y += lh; continue; }
    // lay them out in lines
    size_t i = 0;
    while (i < words.size()) {
      size_t j = i;
      float lw = 0;
      while (j < words.size()) {
        float ww = ui.width(size, words[j].first) + (j > i ? ui.width(size, " ") : 0);
        if (j > i && lw + ww > w) break;
        lw += ww; j++;
      }
      float cx = center ? x + (w - lw) / 2 : x;
      for (size_t k = i; k < j; k++) {
        if (k > i) cx += ui.width(size, " ");
        ui.text(size, cx, y, words[k].first, words[k].second ? rgb(0xffe6ec) : color);
        cx += ui.width(size, words[k].first);
      }
      y += lh;
      i = j;
    }
  }
}
}  // namespace

int Game::starCount() const { int n = 0; for (int i = 0; i < 5; i++) n += star(i); return n; }
// the five stars: Night 5, Night 6, Last Customer (all 20), every paper found, the true ending
bool Game::star(int i) const {
  switch (i) {
    case 0: return save.beat5;
    case 1: return save.beat6;
    case 2: return save.beatMax;
    case 3: return lore.mainFound(save.lore) >= lore.mainPapers;
    default: return save.trueEnd;
  }
}

void Game::showTitle() {
  state = G_MENU;
  stopCall(); viewer = -1;
  walterEv.stage = WS_OFF; crash = Crash(); walter.show(false);
  hud.setVisible(false); hud.message("");
  if (!castReady) hud.message("could not load the cast", "see ux0:data/tinheart/log.txt");
  audio.stopAmbience(); audio.stopMusic();
  if (audio.ready) audio.musicBox(0.14f);
  int zero[A_COUNT] = {0, 0, 0, 0};
  director.reset(new Director(zero, NightFeatures()));
  faults = Faults(false);
  finale = Finale(); jump = Jump(); overT = -1;
  for (int i = 0; i < A_COUNT; i++) { placed[i].clear(); standRoom[i] = R_COUNT; standSpot[i] = -1; if (chars[i]) chars[i]->hasLook = false; }
  life.reset(); mover.resetAll();
  card.stop();
  cams.up = false; cams.anim = 0;
  lore.walterHat(true); lore.setNight(0, {}, false); clipCard.hide(); archiveCard.free();
  std::vector<MenuItem> items;
  items.push_back({"NEW GAME", [this]() { save.night = 1; writeSave(save); startNight(1); }, !castReady});
  char cont[48];
  snprintf(cont, sizeof cont, "CONTINUE  \xc2\xb7  NIGHT %d", std::min(save.night, 5));
  items.push_back({cont, [this]() { startNight(std::min(save.night, 5)); }, !castReady || save.night <= 1});
  // with night select on (karlo mode), Night 6 and the Custom Night live in there
  if (save.dev) items.push_back({"NIGHT SELECT", [this]() { openNightSelect(); }, !castReady});
  else {
    if (save.beat5) items.push_back({"NIGHT 6", [this]() { startNight(6); }, !castReady});
    if (save.beat6) items.push_back({"CUSTOM NIGHT", [this]() { openCustom(); }, !castReady});
  }
  if (save.beat5 || !save.lore.empty() || !save.memories.empty()) items.push_back({"EXTRAS", [this]() { extrasMain(); }});
  items.push_back({"HOW TO PLAY", [this]() { openHowTo(); }});
  items.push_back({"OPTIONS", [this]() { openOptions(); }});
  items.push_back({"CREDITS", [this]() { openCredits(); }});
  items.push_back({"QUIT", []() { plat::quit(); }});
  menus.title(items, starCount(), "an original game by Karlo  \xc2\xb7  contains flashing lights and loud sounds", VERSION);
}

// the dev code ("karlo" typed in the browser; here: tap the logo seven times): everything unlocked, NIGHT SELECT on
// the title, and SKIP NIGHT in the pause menu
void Game::karloMode() {
  save.night = std::max(save.night, 5); save.beat5 = save.beat6 = save.beatCustom = save.beatMax = true; save.dev = true;
  save.lore.clear();
  for (size_t i = 0; i < lore.clips.size(); i++) save.lore.push_back((int)i);
  save.memories = {1, 2, 3, 4, 5, 6};
  save.challenges.clear();
  for (const Challenge& c : CHALLENGES) save.challenges.push_back(c.name);
  save.heart = save.trueEnd = save.walter = true;
  writeSave(save);
  audio.fixed();
  hud.toast("\xe2\x99\xa5 KARLO MODE \xe2\x99\xa5\neverything unlocked \xc2\xb7 NIGHT SELECT is on the title", 5);
  if (state == G_MENU && !jump.on) showTitle();
}

void Game::openNightSelect() {
  std::vector<MenuItem> it;
  for (int n = 1; n <= 6; n++) {
    char l[16];
    snprintf(l, sizeof l, "NIGHT %d", n);
    it.push_back({l, [this, n]() { startNight(n); }});
  }
  it.push_back({"CUSTOM NIGHT", [this]() { openCustom(); }});
  it.push_back({"BACK", [this]() { showTitle(); }});
  menus.panel("NIGHT SELECT", "karlo mode \xc2\xb7 SKIP NIGHT is in the pause menu", it);
}

void Game::openHowTo() {
  static const std::vector<std::string> TEXT = {
      "Survive 12 AM to 6 AM. Everything you use drains power; at 0% the lights go out.",
      "#controls",
      "*L* / *R* shutters \xc2\xb7 *\xe2\x96\xa1* / *\xe2\x97\x8b* hall lights \xc2\xb7 *\xc3\x97* blinds \xc2\xb7 *\xe2\x96\xb3* camera tablet \xc2\xb7 d-pad *\xe2\x96\xb2* breaker RESET",
      "tablet: *\xe2\x97\x80* *\xe2\x96\xb6*, the stick or a tap on the map change camera \xc2\xb7 *\xc3\x97* the jingle there",
      "look: stick, d-pad or drag \xc2\xb7 *START* pause \xc2\xb7 *SELECT* mute Dean \xc2\xb7 office buttons drop the tablet",
      "#the cast",
      "*Parfait* (stage) only moves while the tablet is up. Follows the jingle if it's close.",
      "*Mint* (CAM 3): keep checking on her. A shut door holds her, but her bangs cost power.",
      "*Yuzu* (CAM 6) crouches and spins her wheels, then sprints for the left door: *L!*",
      "*Goma* (east): only the light scares her off, through the open door. Shut, she waits.",
      "#tips",
      "Jingle: kitchen = Yuzu fetches an order \xc2\xb7 east hall = Goma runs \xc2\xb7 Parfait follows \xc2\xb7 2% power",
      "Window: knocking means Mint is at the glass: roll the blinds down (*\xc3\x97*)",
      "Papers: spot one on a camera or your desk, *tap* it or press *\xe2\x96\xbc*: the caf\xc3\xa9's story",
  };
  menus.panel("HOW TO PLAY", "", {{"BACK", [this]() { showTitle(); }}},
              [](Ui& ui) { richText(ui, X0 + 14 * U, 49 * U, W - 28 * U, FS_TINY, 18 * 1.15f, TEXT, rgb(0xd8d0bc)); });
}

void Game::openOptions() {
  Settings* s = &save.settings;
  auto change = [this]() { applySettings(); writeSave(save); };
  std::vector<MenuItem> it;
  MenuItem vol;
  vol.label = "Volume"; vol.kind = IK_ROW;
  vol.value = [s]() { char b[8]; snprintf(b, sizeof b, "%d%%", (int)std::lround(s->volume * 100)); return std::string(b); };
  vol.adjust = [s, change](int d) { s->volume = std::max(0.0f, std::min(1.0f, std::round((s->volume + d * 0.1f) * 10) / 10)); change(); };
  it.push_back(vol);
  MenuItem wob;
  wob.label = "Vertex wobble"; wob.kind = IK_ROW;
  wob.value = [s]() { const char* n[3] = {"off", "PS1", "heavy"}; return std::string(n[s->wobble]); };
  wob.adjust = [s, change](int d) { s->wobble = (s->wobble + d + 3) % 3; change(); };
  it.push_back(wob);
  MenuItem dit;
  dit.label = "Dither"; dit.kind = IK_ROW;
  dit.value = [s]() { return std::string(s->dither ? "on" : "off"); };
  dit.adjust = [s, change](int) { s->dither = !s->dither; change(); };
  it.push_back(dit);
  MenuItem aff;
  aff.label = "Texture warp"; aff.kind = IK_ROW;
  aff.value = [s]() { const char* n[3] = {"off", "some", "full"}; return std::string(n[s->affine]); };
  aff.adjust = [s, change](int d) { s->affine = (s->affine + d + 3) % 3; change(); };
  it.push_back(aff);
  MenuItem fps;
  fps.label = "FPS counter"; fps.kind = IK_ROW;
  fps.value = [s]() { return std::string(s->fps ? "on" : "off"); };
  fps.adjust = [s, change](int) { s->fps = !s->fps; change(); };
  it.push_back(fps);
  it.push_back({"ERASE SAVE", [this]() { confirmErase(); }});
  it.push_back({"BACK", [this]() { showTitle(); }});
  menus.panel("OPTIONS", "", it);
}

// ERASE SAVE's are-you-sure (1.0.2): what goes, what stays
void Game::confirmErase() {
  menus.panel("ERASE SAVE?",
              "Every night you've reached, Night 6, the Custom Night and its challenges, the Extras, the papers, the memories, the stars and "
              "karlo mode go back to the start. Your options stay. This can't be undone.",
              {{"ERASE EVERYTHING", [this]() { eraseSave(); }}, {"BACK", [this]() { openOptions(); }}});
  menus.select(1);
}
void Game::eraseSave() {
  Settings keep = save.settings;
  save = Save();
  save.settings = keep;
  writeSave(save);
  showTitle();
  hud.toast("save erased", 3);
}

void Game::openCredits() {
  static const std::vector<std::string> TEXT = {
      "*Caf\xc3\xa9 Tin Heart: Closing Time*", "created by *Karlo*", "",
      "Cast built from CC0 VRoid Studio sample models by VRoid Project (pixiv Inc.):",
      "Parfait: AvatarSample_G \xc2\xb7 Mint: AvatarSample_F \xc2\xb7 Yuzu: AvatarSample_E", "Goma: Sendagaya Shino \xc2\xb7 ???: Base_Male", "",
      "Voices: Chatterbox-Turbo by Resemble AI (MIT), from synthetic voices made with Kokoro-82M (Apache-2.0)", "",
      "Fonts: VT323 by Peter Hull, UnifrakturMaguntia by j. 'mach' wust, Oswald by Vernon Adams (SIL OFL 1.1)",
      "PS Vita version built with VitaSDK, vitaGL and stb", "All other art, sound and music is original and made in code."};
  menus.panel("CREDITS", "", {{"LICENCES", [this]() { openLicences(); }}, {"BACK", [this]() { showTitle(); }}},
              [this](Ui& ui) { richText(ui, X0 + 20 * U, 48 * U, W - 40 * U, FS_TINY, 18 * 1.15f, TEXT, rgb(0xd8d0bc), true); }, PL_ROWBUTTONS);
}

// the third-party licences (assets/licenses.txt), in a scrolling box (the d-pad or the right stick scroll it)
void Game::openLicences() {
  if (licenceLines.empty()) {
    std::vector<uint8_t> d = plat::readFile("assets/licenses.txt");
    std::stringstream in(std::string(d.begin(), d.end()));
    std::string l;
    while (std::getline(in, l)) {
      // {SOURCE} says where this build's source code is published
      size_t at = l.find("{SOURCE}");
      if (at != std::string::npos)
        l.replace(at, 8, *TINHEART_SOURCE_URL ? std::string("Its full source code is at ") + TINHEART_SOURCE_URL + "."
                                              : std::string("Ask Karlo for its source code."));
      licenceLines.push_back(l);
    }
    if (licenceLines.empty()) licenceLines.push_back("The licences file is missing from this copy of the game.");
  }
  menus.panel("LICENCES", "", {{"BACK", [this]() { openCredits(); }}}, [this](Ui& ui) {
    float bx = X0 + 22 * U, by = 48 * U, bw = W - 44 * U, bh = H - 48 * U - 40 * U, lh = 19;
    ui.rect(bx, by, bw, bh, V3(0, 0, 0), 0.35f);
    ui.frame(bx, by, bw, bh, 1, rgb(0x4a4058));
    // wrap once per draw (cheap enough for a few hundred lines)
    std::vector<std::string> all;
    for (const std::string& l : licenceLines) for (const std::string& w : ui.wrap(FS_TINY, l, bw - 16)) all.push_back(w);
    menus.scrollMax = std::max(0.0f, all.size() * lh - (bh - 12));
    int first = (int)(menus.scroll / lh);
    for (int i = first; i < (int)all.size(); i++) {
      float y = by + 6 + i * lh - menus.scroll;
      if (y + lh > by + bh - 4) break;
      if (y >= by + 2) ui.text(FS_TINY, bx + 8, y, all[i], rgb(0xd8d0bc), 1, AL_LEFT, false);
    }
    ui.text(FS_TINY, X0 + W / 2, by + bh + 4, "\xe2\x96\xb2 \xe2\x96\xbc scroll", rgb(0x6e675a), 1, AL_CENTER, false);
  });
  menus.scrollable = true;
}

void Game::openCustom() {
  std::vector<MenuItem> it;
  MenuItem ch;
  ch.label = "Challenge"; ch.kind = IK_ROW;
  ch.value = [this]() {
    int c = challengeFor(customLevels);
    if (c < 0) return std::string("custom");
    return std::string(CHALLENGES[c].name) + (has(save.challenges, std::string(CHALLENGES[c].name)) ? " \xe2\x9c\x93" : "");
  };
  ch.adjust = [this](int d) {
    int c = challengeFor(customLevels);
    c = c < 0 ? (d > 0 ? 0 : 4) : (c + d + 5) % 5;
    for (int i = 0; i < A_COUNT; i++) customLevels[i] = CHALLENGES[c].levels[i];
    int s = menus.selected();
    openCustom();
    menus.select(s);
  };
  it.push_back(ch);
  for (int i = 0; i < A_COUNT; i++) {
    MenuItem r;
    r.label = NAMES[i]; r.kind = IK_ROW; r.sub = BLURB[i];
    r.value = [this, i]() { return std::to_string(customLevels[i]); };
    r.adjust = [this, i](int d) {
      customLevels[i] = std::max(0, std::min(20, customLevels[i] + d));
      int s = menus.selected();
      openCustom();
      menus.select(s);
    };
    it.push_back(r);
  }
  it.push_back({"START", [this]() { startNight(7); }});
  it.push_back({"BACK", [this]() { if (save.dev) openNightSelect(); else showTitle(); }});
  int c = challengeFor(customLevels);
  std::string blurb = c >= 0 ? CHALLENGES[c].blurb : "set each one's aggression, 0-20, or pick a challenge";
  menus.panel("CUSTOM NIGHT", blurb, it);
  menus.rowsTop = 62 * U;
}

// ---------------------------------------------------------------- Extras (ui/extras.ts)
void Game::extrasMain() {
  viewer = -1; stopCall(); archiveCard.free(); walter.show(false);
  for (int i = 0; i < A_COUNT; i++) placed[i].clear();
  mover.resetAll();
  static const char* STAR_TEXT[5] = {"beat Night 5", "beat Night 6", "beat Last Customer (all on 20)", "find all 12 papers", "let them close"};
  std::vector<MenuItem> it;
  it.push_back({"THE CAST", [this]() { extrasCast(0); }, !save.beat5});
  it.push_back({"JUMPSCARES", [this]() { extrasJumps(); }, !save.beat5});
  it.push_back({"VOICEMAILS", [this]() { extrasVoices(); }});
  char a[32], m[32];
  snprintf(a, sizeof a, "ARCHIVE  %d / %d", lore.mainFound(save.lore), lore.mainPapers);
  snprintf(m, sizeof m, "MEMORIES  %d / 6", (int)save.memories.size());
  it.push_back({a, [this]() { extrasArchive(save.lore.empty() ? -1 : save.lore[0]); }, save.lore.empty()});
  it.push_back({m, [this]() { extrasMemories(); }, save.memories.empty()});
  it.push_back({"BACK", [this]() { showTitle(); }});
  menus.panel("EXTRAS", "", it, [this](Ui& ui) {
    // the last star stays a secret until it's earned
    for (int i = 0; i < 5; i++) {
      std::string s = std::string("\xe2\x98\x85 ") + (i == 4 && !star(i) ? "? ? ?" : STAR_TEXT[i]);
      ui.text(FS_SMALL, X0 + W / 2, 50 * U + i * 25, s, star(i) ? rgb(0xffd84a) : rgb(0x6a6458), 1, AL_CENTER);
    }
  });
}

void Game::extrasCast(int i) {
  const int n = A_COUNT + 1;
  std::vector<MenuItem> nav = {{"NEXT", [this, i, n]() { extrasCast((i + 1) % n); }},
                               {"PREVIOUS", [this, i, n]() { extrasCast((i + n - 1) % n); }},
                               {"BACK", [this]() { extrasMain(); }}};
  bool walter = i == A_COUNT;
  this->walter.show(false);
  viewer = walter ? (save.walter ? 4 : 5) : i;
  viewerYaw = 0;
  for (int k = 0; k < A_COUNT; k++) { placed[k].clear(); if (chars[k]) chars[k]->hasLook = false; }
  mover.resetAll();
  const CastInfo* c = walter ? (save.walter ? &CAST_INFO[4] : nullptr) : &CAST_INFO[i];
  menus.panel("", "", nav, [c](Ui& ui) {
    const char* name = c ? c->name : "? ? ?";
    const char* role = c ? c->role : "table four";
    const char* rule = c ? c->rule : "Some regulars never leave.";
    ui.text(FS_HUGE, X0 + 20 * U, 40 * U - 6, name, rgb(0xffe6ec));
    ui.text(FS_SMALL, X0 + 21 * U, 74 * U, role, rgb(0xf4a6bb));
    float y = 92 * U;
    for (const std::string& l : ui.wrap(FS_SMALL, rule, 140 * U)) { ui.text(FS_SMALL, X0 + 21 * U, y, l, rgb(0xd8d0bc)); y += 26; }
    if (c) {
      y += 5 * U;
      for (const std::string& l : ui.wrap(FS_TINY, c->bio, 140 * U)) { ui.text(FS_TINY, X0 + 21 * U, y, l, rgb(0xb8ae9a)); y += 21; }
    }
  }, PL_VIEWER);
}

void Game::extrasJumps() {
  viewer = -1;
  std::vector<MenuItem> it;
  for (int i = 0; i < A_COUNT; i++) {
    std::string up = NAMES[i];
    for (char& ch : up) ch = (char)toupper(ch);
    it.push_back({up, [this, i]() { menus.hide(); previewJump((AgentId)i, [this]() { extrasJumps(); }); }});
  }
  it.push_back({"BACK", [this]() { extrasMain(); }});
  menus.panel("JUMPSCARES", "turn your volume down a bit", it);
}

void Game::extrasVoices() {
  auto avail = [this](int n) { return n == 6 ? save.beat5 : save.beat5 || n <= save.night; };
  std::vector<MenuItem> it;
  for (int n = 1; n <= 6; n++) {
    char l[16];
    snprintf(l, sizeof l, "NIGHT %d", n);
    it.push_back({avail(n) ? l : "? ? ?", [this, n]() { playVoicemail(std::to_string(n)); }, !avail(n)});
  }
  if (save.trueEnd) it.push_back({"EPILOGUE", [this]() { playVoicemail("epilogue"); }});
  it.push_back({"BACK", [this]() { stopCall(); extrasMain(); }});
  menus.panel("VOICEMAILS", "Dean's messages", it);
}

void Game::extrasArchive(int sel) {
  std::vector<MenuItem> it;
  std::vector<int> ids;
  for (size_t i = 0; i < lore.clips.size(); i++) {
    const Clipping& k = lore.clips[i];
    bool got = has(save.lore, (int)i);
    if (k.secret && !got) continue;  // the secret one only shows up once it's found
    MenuItem m;
    m.kind = IK_LIST;
    char l[96];
    if (k.secret) snprintf(l, sizeof l, "\xe2\x98\x85 %s", k.title.c_str());
    else if (got) snprintf(l, sizeof l, "%d. %s", (int)i + 1, k.title.c_str());
    else snprintf(l, sizeof l, "%d. ? ? ?", (int)i + 1);
    m.label = l; m.disabled = !got;
    if (k.secret) m.color = rgb(0xff8aa8);
    it.push_back(m);
    ids.push_back((int)i);
  }
  if (save.heart) {
    MenuItem m;
    m.kind = IK_LIST; m.label = "\xe2\x99\xa5 THE FIFTH TIN HEART"; m.color = rgb(0xffd27a);
    it.push_back(m);
    ids.push_back(HEART);
  }
  it.push_back({"BACK", [this]() { archiveCard.free(); extrasMain(); }});
  menus.panel("ARCHIVE", "", it, [this](Ui& ui) {
    if (!archiveCard.tex) return;
    // left 148u, right 12u, from 44u down: the card fitted in
    float ax = X0 + 148 * U, aw = W - 160 * U, ay = 44 * U, ah = H - 44 * U - 48 * U;
    float w = (float)archiveCard.w, h = (float)archiveCard.h, k = std::min(1.0f, std::min(aw / w, ah / h));
    ui.image(archiveCard.tex, ax + (aw - w * k) / 2, ay, w * k, h * k);
  }, PL_LIST);
  menus.onSelect = [this, ids](int s) { if (s >= 0 && s < (int)ids.size()) archiveCard.load(ids[s]); };
  int first = 0;
  for (size_t k = 0; k < ids.size(); k++) if (ids[k] == sel) first = (int)k;
  menus.select(first);
}

void Game::extrasMemories() {
  std::vector<MenuItem> it;
  for (int n = 1; n <= 6; n++) {
    bool seen = has(save.memories, n);
    if (n == 6 && !seen) continue;
    it.push_back({seen ? MEMORY_TITLES[n - 1] : "? ? ?", [this, n]() { menus.hide(); showMemory(n, [this]() { extrasMemories(); }); }, !seen});
  }
  it.push_back({"BACK", [this]() { extrasMain(); }});
  menus.panel("MEMORIES", "8-bit, from the caf\xc3\xa9's past", it);
}

// Extras > Jumpscares: her jumpscare at the office camera, then back to the menu
void Game::previewJump(AgentId id, std::function<void()> done) {
  if (!chars[id]) { if (done) done(); return; }
  jump = Jump(); jump.on = true; jump.id = id; jump.preview = true; jump.done = done;
  view.look(0);
  Character& ch = *chars[id];
  ch.setVariant("lunge"); ch.scream_ = 1; ch.glow = 1.6f; ch.visible = true; ch.hasLook = false;
  view.shake = 1.4f;
  audio.scream();
}

// Extras > Voicemails
void Game::playVoicemail(const std::string& key) {
  stopCall();
  const Voicemail* vm = voicemailFor(key);
  if (!vm) return;
  call = Call(); call.on = true; call.vm = vm; call.t = -0.3f;
}

// the 8-bit memories come with memory.cpp; until then they end at once
void Game::showMemory(int night, std::function<void()> done) {
  clipCard.hide();
  memory.start(night, [done]() { if (done) done(); });
}
