#include "memory.h"
#include "hud.h"
#include "mathx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace mem {
Memory* Memory::current = nullptr;
namespace {
float rnd() { return frand() * 0.999999f; }
int ri(float v) { return (int)std::floor(v + 0.5f); }  // Math.round
}  // namespace

// ======================================================================== canvas
static int hexv(char ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : 0; }
void Canvas::fill(const char* css) {  // "#rgb", "#rrggbb", "rgb(r,g,b)", "rgba(r,g,b,a)"
  a = 1;
  if (css[0] == '#') {
    if (strlen(css + 1) == 3) { r = hexv(css[1]) * 17 / 255.0f; g = hexv(css[2]) * 17 / 255.0f; b = hexv(css[3]) * 17 / 255.0f; }
    else { r = (hexv(css[1]) * 16 + hexv(css[2])) / 255.0f; g = (hexv(css[3]) * 16 + hexv(css[4])) / 255.0f; b = (hexv(css[5]) * 16 + hexv(css[6])) / 255.0f; }
    return;
  }
  float v[4] = {0, 0, 0, 1};
  const char* p = strchr(css, '(');
  for (int i = 0; i < 4 && p; i++) {
    char* e = nullptr;
    v[i] = strtof(p + 1, &e);
    p = strchr(e, ',');
  }
  r = v[0] / 255; g = v[1] / 255; b = v[2] / 255; a = v[3];
}
void Canvas::rect(float x, float y, float w, float h) {
  int x0 = ri(x), y0 = ri(y), x1 = ri(x + w), y1 = ri(y + h);
  x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(W, x1); y1 = std::min(H, y1);
  float k = a * alpha;
  if (k <= 0) return;
  if (k >= 1) {
    const uint8_t R = (uint8_t)(r * 255 + 0.5f), G = (uint8_t)(g * 255 + 0.5f), B = (uint8_t)(b * 255 + 0.5f);
    for (int yy = y0; yy < y1; yy++)
      for (int xx = x0; xx < x1; xx++) { uint8_t* p = &px[(yy * W + xx) * 4]; p[0] = R; p[1] = G; p[2] = B; p[3] = 255; }
    return;
  }
  for (int yy = y0; yy < y1; yy++)
    for (int xx = x0; xx < x1; xx++) {
      uint8_t* p = &px[(yy * W + xx) * 4];
      p[0] = (uint8_t)(p[0] + (r * 255 - p[0]) * k + 0.5f);
      p[1] = (uint8_t)(p[1] + (g * 255 - p[1]) * k + 0.5f);
      p[2] = (uint8_t)(p[2] + (b * 255 - p[2]) * k + 0.5f);
      p[3] = 255;
    }
}

// ======================================================================== coroutines
void Wait::await_suspend(std::coroutine_handle<> h) { Memory::current->waits.push_back({test, h}); }
Task Task::promise_type::get_return_object() {
  auto h = std::coroutine_handle<promise_type>::from_promise(*this);
  if (Memory::current) Memory::current->frames.push_back(h);
  return Task{h};
}
void Task::promise_type::Final::await_suspend(std::coroutine_handle<promise_type> h) noexcept {
  auto& p = h.promise();
  p.finished = true;
  if (p.cont && Memory::current) Memory::current->waits.push_back({[]() { return true; }, p.cont});
}

// ======================================================================== drawing (engine.ts drawPerson, heart)
static void drawPerson(Canvas& c, const Ent& e, float t) {
  int x = ri(e.x) - 4, y = ri(e.y - e.hop) - 12;
  const Look& L = e.look;
  const char* skin = L.skin ? L.skin : "#f3dccb";
  c.fill("rgba(0,0,0,0.3)"); c.rect(x + 1, ri(e.y) - 1, 6, 2);
  int step = e.walking ? (int)std::floor(t * 8) % 2 : 0;
  c.fill(L.skates ? "#e8c040" : "#2a2430");
  c.rect(x + 2, y + 10, 1, 2 - step); c.rect(x + 5, y + 10, 1, 1 + step);
  c.fill(L.dress); c.rect(x + 1, y + 6, 6, 3); c.rect(x, y + 8, 8, 2);
  if (L.apron) { c.fill("#f4f0ec"); c.rect(x + 2, y + 6, 4, 4); }
  if (L.coat) { c.fill("#e8e8e0"); c.rect(x + 1, y + 6, 2, 4); c.rect(x + 5, y + 6, 2, 4); }
  c.fill(skin); c.rect(x, y + 6, 1, 3); c.rect(x + 7, y + 6, 1, 3);
  c.rect(x + 1, y + 1, 6, 5);
  c.fill(L.hair);
  c.rect(x + 1, y, 6, 2); c.rect(x, y + 1, 1, 4); c.rect(x + 7, y + 1, 1, 4);
  if (e.dir == UP) c.rect(x + 1, y + 1, 6, 5);
  if (L.bun) c.rect(x + 3, y - 2, 2, 2);
  if (L.cap) { c.fill(L.cap); c.rect(x, y - 1, 8, 2); c.rect(x + (e.dir == LEFT ? -1 : 6), y + 1, 3, 1); }
  c.fill(e.glow ? (rnd() < 0.85f ? "#ff3048" : "#ffffff") : "#1a1420");
  if (e.dir == DOWN) { c.rect(x + 2, y + 3, 1, 1); c.rect(x + 5, y + 3, 1, 1); }
  else if (e.dir == LEFT) c.rect(x + 1, y + 3, 1, 1);
  else if (e.dir == RIGHT) c.rect(x + 6, y + 3, 1, 1);
}
static void heart(Canvas& c, float fx, float fy, const char* col = "#ff7aa0") {
  int x = ri(fx), y = ri(fy);
  c.fill(col);
  c.rect(x, y, 2, 1); c.rect(x + 3, y, 2, 1); c.rect(x, y + 1, 5, 1); c.rect(x + 1, y + 2, 3, 1); c.rect(x + 2, y + 3, 1, 1);
}

// ======================================================================== the script API
Wait Memory::say(const std::string& text, const std::string& who) {
  typing.on = true; typing.full = text; typing.who = who; typing.shown = 0;
  return Wait{[this]() { return !typing.on; }};
}
// let the player walk until they're near the target (a point or someone)
Task Memory::reach(Target target, float r) {
  marker = target; hasMarker = true; control = true; hasGoal = false;
  co_await Wait{[this, target, r]() { return player && std::hypot(player->x - target.X(), player->y - target.Y()) < r; }};
  hasMarker = false; control = false; vx = vy = 0; hasGoal = false;
  if (player) player->walking = false;
}
Wait Memory::walk(Ent* e, float x, float y, float speed) {
  if (speed > 0) e->speed = speed;
  e->hasTarget = true; e->tx = x; e->ty = y;
  return Wait{[e]() { return !e->hasTarget; }};
}
Wait Memory::wait(float sec) { float end = t + sec; return Wait{[this, end]() { return t >= end; }}; }
Wait Memory::fadeTo(float v, float sec) {
  fadeTarget = v; fadeSpeed = 1 / std::max(0.01f, sec);
  return Wait{[this, v]() { return fade == v; }};
}
// a title card over black
Task Memory::title(const std::string& text, const std::string& sub, float sec) {
  fade = 1; fadeTarget = 1;
  titleText = text; titleSub = sub; titleOn = true;
  co_await wait(sec);
  titleOn = false;
  co_await fadeTo(0, 0.8f);
}
void Memory::hearts(float x, float y, int n, const char* col) {
  for (int i = 0; i < n; i++) parts.push_back({x + (rnd() - 0.5f) * 10, y - rnd() * 4, -8 - rnd() * 10, 1.2f + rnd(), col});
}
float Memory::play(const std::vector<Note>& notes, float beat, float vol, int type, float detune) {
  std::vector<Audio::Note> n;
  for (auto& x : notes) n.push_back({x.midi, x.beats});
  return audio.chip(n, beat, vol, type, detune);
}

// ======================================================================== the scripts (memories.ts)
namespace {
const Look PARFAIT = {"#f28aa8", "#e05a8a", nullptr, true};
const Look MINT = {"#7fd6bf", "#2a2a3a", nullptr, true};
const Look YUZU = {"#f4cf4a", "#f08a3a", nullptr, true, nullptr, false, false, true};
const Look GOMA = {"#3a3640", "#5a4a6a"};
const Look HANA = {"#5a3a2a", "#3a6a5a", nullptr, false, nullptr, true, true};
const Look GUARD = {"#3a2a20", "#3a4a7a", nullptr, false, "#25305a"};
const Look WALTER = {"#d0d0c8", "#6a5a48", nullptr, false, "#5a5248"};
const Look MOVER = {"#3a2a20", "#2a4a8a", nullptr, false, "#e0a020"};
const Look FOREMAN = {"#6a5a50", "#2a4a8a", nullptr, false, "#d8d8d8"};
Look guest(int i) {
  static const char* H[5] = {"#3a2a20", "#c08040", "#202020", "#906040", "#d8d0c0"};
  static const char* D[5] = {"#4a7ab0", "#b04a4a", "#4a9a5a", "#9a7a3a", "#7a4aa0"};
  return Look{H[i % 5], D[(i * 3) % 5]};
}
// the café jingle, as a chip tune (the same tune the PA plays)
const std::vector<Note> JINGLE = {{72, 1}, {76, 1}, {79, 1}, {84, 2}, {81, 1}, {79, 1}, {76, 1}, {77, 1}, {74, 1}, {72, 3}};
const std::vector<Note> MUSIC_BOX = {{81, 1}, {84, 1}, {88, 1}, {86, 2}, {84, 1}, {81, 1}, {79, 2}, {81, 3}};
std::vector<Note> slice(const std::vector<Note>& v, size_t a, size_t b = 999) { return std::vector<Note>(v.begin() + std::min(a, v.size()), v.begin() + std::min(b, v.size())); }
enum { SINE = 0, SQUARE = 1, SAW = 2, TRI = 3 };

// ---------------- scenery ----------------
void tiles(Canvas& c, int x0, int y0, int x1, int y1, const char* a, const char* b, int s = 8) {
  for (int y = y0; y < y1; y += s)
    for (int x = x0; x < x1; x += s) { c.fill(((x - x0) / s + (y - y0) / s) % 2 ? a : b); c.rect(x, y, std::min(s, x1 - x), std::min(s, y1 - y)); }
}
void wall(Canvas& c, const char* paper, const char* trim, int h = 16) {
  c.fill(paper); c.rect(0, 0, W, h);
  c.fill(trim); c.rect(0, h - 2, W, 2);
  for (int x = 4; x < W; x += 12) { c.fill("rgba(255,255,255,0.12)"); c.rect(x, 3, 2, 2); c.rect(x + 6, 8, 2, 2); }
}
void table(Canvas& c, int x, int y, bool cup = false) {
  c.fill("rgba(0,0,0,0.25)"); c.rect(x - 6, y - 1, 13, 4);
  c.fill("#7a4a2a"); c.rect(x - 6, y - 5, 12, 6); c.rect(x - 5, y - 6, 10, 8);
  c.fill("#9a6a42"); c.rect(x - 4, y - 5, 8, 2);
  if (cup) { c.fill("#fff4f0"); c.rect(x - 1, y - 6, 3, 3); c.fill("#f28aa8"); c.rect(x - 1, y - 7, 3, 1); }
}
void door(Canvas& c, int x, int y, int w = 16) { c.fill("#3a2418"); c.rect(x, y, w, 4); c.fill("#e0b040"); c.rect(x + w - 4, y + 1, 1, 2); }
void stage(Canvas& c, int x, int y, int w, int h) {
  c.fill("#8a1a2a"); c.rect(x - 4, 0, w + 8, 16);
  for (int i = x - 4; i < x + w + 4; i += 4) { c.fill("#6a1220"); c.rect(i, 0, 1, 16); }
  c.fill("#9a6a40"); c.rect(x, y, w, h);
  for (int i = y + 3; i < y + h; i += 4) { c.fill("#7a5030"); c.rect(x, i, w, 1); }
  c.fill("#5a3a20"); c.rect(x, y + h, w, 2);
  for (int i = x + 6; i < x + w; i += 16) { c.fill("#ffe8a0"); c.rect(i, y + h - 1, 2, 1); }
}
void clockFace(Canvas& c, int x, int y, float hh) {
  c.fill("#f4f0e0"); c.rect(x - 3, y - 3, 7, 7); c.fill("#2a2a2a"); c.rect(x, y - 2, 1, 3);
  float a = (hh / 12) * 6.2831853f;
  c.rect(x + ri(std::sin(a) * 2), y - ri(std::cos(a) * 2), 1, 1);
}
// what's always on table four: Walter's hat on the table, Hana's coat over a chair
void tableFour(Canvas& c, int x, int y, bool coat = true) {
  c.fill("#5a5248"); c.rect(x - 3, y - 7, 5, 1); c.rect(x - 2, y - 8, 3, 1);
  if (coat) { c.fill("#3a6a5a"); c.rect(x + 7, y - 6, 3, 6); c.fill("#e8e8e0"); c.rect(x + 7, y - 6, 3, 1); }
}
void crate(Canvas& c, int x, int y, int s = 10) {
  c.fill("#8a6a3a"); c.rect(x, y, s, s); c.fill("#5a4020"); c.rect(x, y, s, 1); c.rect(x, y + s - 1, s, 1); c.rect(x, y, 1, s); c.rect(x + s - 1, y, 1, s);
  c.rect(x + 1, y + 1, s - 2, 1);
}
using P = std::pair<int, int>;
// the dining hall: stage at the top, tables, the front door at the bottom (night = dimmer palette)
void diningHall(Canvas& c, bool night, const std::vector<bool>& cups, const std::vector<P>& at) {
  wall(c, night ? "#5a3040" : "#d07a90", night ? "#3a1828" : "#7a2238");
  tiles(c, 0, 16, W, H, night ? "#4a3a44" : "#e8c6cc", night ? "#5a4852" : "#f6e8ea");
  stage(c, 48, 16, 64, 20);
  for (size_t i = 0; i < at.size(); i++) table(c, at[i].first, at[i].second, i < cups.size() && cups[i]);
  door(c, 72, H - 4);
  clockFace(c, 126, 7, night ? 11 : 9);
}
std::vector<Memory::Box> tableSolids(const std::vector<P>& at) {
  std::vector<Memory::Box> s;
  for (auto& p : at) s.push_back({(float)p.first - 6, (float)p.second - 6, 12, 7});
  return s;
}

// ---------------- the memories ----------------
Task opening(Memory& m) {
  std::vector<P> T = {{28, 66}, {64, 78}, {100, 66}, {132, 90}, {36, 100}};
  std::vector<bool> cups(5, false);
  m.draw = [&](Canvas& c, float) { diningHall(c, false, cups, T); };
  m.solids = tableSolids(T);
  m.bounds = {6, 20, W - 6, H - 6};
  std::vector<Ent*> guests;
  for (int i = 0; i < 5; i++) { Ent* g = m.add(new Ent(T[i].first + (i % 2 ? 9 : -9), T[i].second + 2, guest(i))); g->dir = UP; guests.push_back(g); }
  Ent* p = m.player = m.add(new Ent(20, 34, PARFAIT));
  p->dir = RIGHT;
  Ent* hana = m.add(new Ent(134, 44, HANA));
  hana->dir = LEFT;
  co_await m.title("MARCH 1996", "opening night");
  co_await m.say("Big night, Parfait! Our very first customers.", "HANA");
  co_await m.say("Go on. The stage is yours!", "HANA");
  co_await m.reach({nullptr, 80, 30}, 7);
  p->dir = DOWN;
  float dur = m.play(JINGLE, 0.2f, 0.08f);
  const int beats = 12;
  for (int i = 0; i < beats; i++) {
    p->hop = i % 2 ? 2 : 0;
    for (Ent* g : guests) if (rnd() < 0.5f) m.hearts(g->x, g->y - 12, 1);
    co_await m.wait(dur / beats);
  }
  p->hop = 0;
  co_await m.say("(the whole caf\xc3\xa9 claps)");
  co_await m.walk(hana, 96, 34);
  hana->dir = LEFT;
  co_await m.say("They love you! Here, I made something for you.", "HANA");
  m.hearts(88, 26, 3, "#e0b040");
  m.play(MUSIC_BOX, 0.32f, 0.07f, TRI);
  co_await m.say("It's your tin heart. I made it from my mother's old music box.", "HANA");
  co_await m.say("She wound it every night when she closed up. It plays when you're happy.", "HANA");
  m.hearts(p->x, p->y - 14, 4);
  co_await m.say("\xe2\x99\xa5", "PARFAIT");
  co_await m.say("And remember the house rules: every guest is seated, served, and waved goodbye.", "HANA");
}

Task dinnerRush(Memory& m) {
  std::vector<P> T = {{40, 60}, {112, 58}, {100, 96}, {44, 96}};
  std::vector<bool> cups(4, false);
  m.draw = [&](Canvas& c, float) {
    diningHall(c, false, cups, T);
    c.fill("#7a4a2a"); c.rect(4, 20, 22, 8); c.fill("#9a6a42"); c.rect(4, 20, 22, 2);  // reception counter
  };
  m.solids = tableSolids(T);
  m.solids.push_back({4, 20, 22, 8});
  m.bounds = {6, 20, W - 6, H - 5};
  Ent* g1 = m.add(new Ent(49, 62, guest(1))); g1->dir = LEFT;
  Ent* g2 = m.add(new Ent(103, 60, guest(2))); g2->dir = RIGHT;
  Ent* leaver = m.add(new Ent(109, 98, guest(3))); leaver->dir = LEFT;
  Ent* walter = m.add(new Ent(34, 98, WALTER)); walter->dir = RIGHT;
  Ent* p = m.player = m.add(new Ent(16, 40, MINT));
  m.boxTop = true;
  co_await m.title("MAY 1998", "the dinner rush");
  co_await m.say("Table two ordered the Tin Heart Parfait.", "MINT");
  co_await m.reach({nullptr, 112, 50}, 9);
  cups[1] = true; m.hearts(g2->x, g2->y - 12, 3);
  co_await m.say("Enjoy! Closing time is at eleven.", "MINT");
  co_await m.say("Evening, Mint! The usual, please.", "MR. PRYCE");
  co_await m.say("Mr. Pryce. Table four, as always.", "MINT");
  co_await m.reach({nullptr, 52, 88}, 9);
  cups[3] = true; m.hearts(walter->x, walter->y - 12, 4);
  co_await m.say("Ha! You never forget. Save me a wave at closing time, eh?", "MR. PRYCE");
  co_await m.say("Always, Mr. Pryce.", "MINT");
  m.walk(leaver, 80, 108, 16);
  co_await m.say("A customer is leaving before closing time.", "!");
  co_await m.reach({leaver}, 11);
  leaver->hasTarget = false; leaver->dir = p->x < leaver->x ? LEFT : RIGHT; p->dir = p->x < leaver->x ? RIGHT : LEFT;
  co_await m.say("Excuse me. Please stay until closing time.", "MINT");
  co_await m.say("I... just need some air. I'll be right back.", "CUSTOMER");
  p->glow = true;
  co_await m.say("Please stay until closing time.", "MINT");
  p->glow = false;
  co_await m.say("...okay.", "CUSTOMER");
  co_await m.walk(leaver, 109, 98, 14);
  leaver->dir = LEFT;
  co_await m.say("Ha! Rules are rules.", "MR. PRYCE");
  co_await m.say("Nobody leaves before the closing song.", "MINT");
  (void)g1;
}

Task storm(Memory& m) {
  float flash = 0;
  m.draw = [&](Canvas& c, float t) {
    c.fill("#2e2e48"); c.rect(0, 0, W, H);
    tiles(c, 0, 16, W, H, "#34344e", "#3a3a56", 16);
    for (int x = 10; x < W; x += 40) { c.fill("#c8c040"); c.rect(x, 60, 20, 2); }
    c.fill("#1e1e30"); c.rect(0, 0, W, 16);
    for (int x = 8; x < W; x += 30) { c.fill(flash > 0 ? "#e8f0ff" : "#3a4a6a"); c.rect(x, 3, 14, 8); }  // high windows
    crate(c, 12, 20); crate(c, 22, 22, 8); crate(c, 128, 96, 12);
    door(c, 140, 16, 14);                                                // the back door, to the street
    c.fill("#14141e"); c.rect(4, H - 6, 18, 6);                          // the way back to the dining hall
    c.fill("#6a6a70"); c.rect(146, 96, 6, 10); c.fill("#e05050"); c.rect(148, 98, 2, 2);  // breaker box
    // rain on the windows
    for (int i = 0; i < 14; i++) {
      float x = std::fmod(i * 23 + t * 70, (float)W), y = std::fmod(i * 7 + t * 90, 12.0f);
      c.fill("#8aa0d0"); c.rect(std::floor(x), std::floor(y) + 2, 1, 2);
    }
  };
  m.top = [&](Canvas& c, float) {
    if (flash > 0) { c.set(1, 1, 1, std::min(0.85f, flash)); c.rect(0, 0, W, H); }
  };
  m.solids = {{12, 20, 18, 10}, {128, 96, 12, 12}};
  m.bounds = {6, 22, W - 6, H - 6};
  Ent* p = m.player = m.add(new Ent(30, 92, YUZU));
  m.skate = true;
  auto strike = [&]() -> Task {
    flash = 1; audio.thunder();
    while (flash > 0) { co_await m.wait(0.05f); flash -= 0.12f; }
    flash = 0;
  };
  co_await m.title("OCTOBER 1999", "the storm");
  co_await m.say("Last delivery of the night! Wheee!", "YUZU");
  co_await m.reach({nullptr, 120, 44}, 10);
  // the closing song starts in the dining hall... and the power dies halfway through it (10:58)
  float songDur = m.play(JINGLE, 0.34f, 0.04f, SQUARE, 10);
  auto blackoutFn = [&]() -> Task {
    co_await m.wait(songDur * 0.55f);
    audio.stopChips();
    m.dark = 0.93f; m.light = 15;
    co_await strike();
  };
  Task blackout = blackoutFn();
  co_await m.say("Ooh, that's the closing song! I'd better hurry back!", "YUZU");
  co_await blackout;
  co_await m.say("Eek! The lights!", "YUZU");
  co_await m.say("Yuzu? Wait by the back door, so nobody trips out there in the dark! I'll find the breaker.", "HANA (far away)");
  strike();
  co_await m.reach({nullptr, 146, 28}, 10);
  p->dir = DOWN;
  co_await m.say("Okay! I'll wait right here!", "YUZU");
  // someone comes through the dark with a match
  Ent* walter = m.add(new Ent(12, H - 4, WALTER));
  m.lights = {{walter->x, walter->y - 8, 9}};
  bool following = true;
  auto followFn = [&]() -> Task {
    while (following) { if (!m.lights.empty()) { m.lights[0].x = walter->x + 3; m.lights[0].y = walter->y - 8; } co_await m.wait(0.016f); }
  };
  Task follow = followFn();
  co_await m.walk(walter, 124, 40, 22);
  walter->dir = RIGHT;
  co_await m.say("Yuzu? Is that you? I can't see a thing in here.", "MR. PRYCE");
  co_await m.say("I'd better get home before this gets any worse. Mind letting an old man out?", "MR. PRYCE");
  p->dir = LEFT; p->glow = true;
  co_await m.say("Please stay until closing time! The song isn't finished!", "YUZU");
  co_await m.say("...Ha. Rules are rules, eh?", "MR. PRYCE");
  co_await m.say("Alright. I'll go wait at my table.", "MR. PRYCE");
  p->glow = false;
  co_await m.walk(walter, 12, H - 4, 18);
  following = false;
  m.lights.clear(); walter->visible = false;
  co_await m.wait(1.4f);
  for (int i = 0; i < 3; i++) { float d = m.play(slice(JINGLE, 0, 4), 0.42f, 0.05f, TRI, 70); co_await m.wait(d + 0.5f); }
  co_await m.say("The song never finished.");
  co_await m.say("Nobody saw Mr. Pryce leave.");
  (void)follow;
}

Task lastDay(Memory& m) {
  bool crateOpen = false, taken = false;
  m.draw = [&](Canvas& c, float) {
    c.fill("#3a2a44"); c.rect(0, 0, W, 16);
    tiles(c, 0, 16, W, H, "#4a3a56", "#544262");
    c.fill("#8a1a2a"); c.rect(0, 16, 16, 62);
    for (int y = 16; y < 78; y += 4) { c.fill("#6a1220"); c.rect(0, y, 16, 1); }  // the curtain
    c.fill("#c8c0d0"); c.rect(120, 2, 24, 12);
    for (int i = 0; i < 8; i++) { c.fill(i % 3 == 1 ? "#5a5060" : "#fff0b0"); c.rect(118 + i * 4, 1, 2, 2); }  // mirror
    c.fill("#7a5a3a"); c.rect(118, 16, 28, 8);  // vanity
    const char* cols[5] = {"#f28aa8", "#7fd6bf", "#f4cf4a", "#3a3640", "#e8e8f0"};
    for (int i = 0; i < 5; i++) { c.fill(cols[i]); c.rect(36 + i * 7, 18, 5, 12); }  // costume rack
    c.fill("#3a3a40"); c.rect(34, 17, 38, 1);
    crate(c, 80, 70, 14);
    if (crateOpen) {
      c.fill("#2a1a10"); c.rect(82, 72, 10, 10);
      for (int i = 0; i < (taken ? 4 : 5); i++) { c.fill("#e0b040"); c.rect(83 + (i % 3) * 3, 73 + (i / 3) * 4, 2, 2); }
    }
    door(c, 70, H - 4);
  };
  m.solids = {{118, 16, 28, 8}, {80, 70, 14, 14}, {34, 16, 38, 14}};
  m.bounds = {4, 22, W - 6, H - 6};
  Ent* p = m.player = m.add(new Ent(9, 50, GOMA)); p->dir = RIGHT;
  Ent* hana = m.add(new Ent(100, 66, HANA)); hana->dir = LEFT;
  co_await m.title("NOVEMBER 1999", "the last day");
  co_await m.say("Goma? I know you're behind the curtain.", "HANA");
  co_await m.say("It's okay. Come here.", "HANA");
  co_await m.reach({hana}, 12);
  hana->dir = p->x < hana->x ? LEFT : RIGHT;
  co_await m.say("I have to close the caf\xc3\xa9. I'm sorry.", "HANA");
  co_await m.say("The police came again today. About Mr. Pryce.", "HANA");
  co_await m.say("You were backstage the night of the storm. If you saw something, you can tell me.", "HANA");
  p->dir = LEFT;  // she looks back at the curtain, and says nothing
  co_await m.wait(1.2f);
  co_await m.say("...", "GOMA");
  p->dir = hana->x > p->x ? RIGHT : LEFT;
  co_await m.say("It's okay. I'll leave you all switched on. Somebody will come. I promise.", "HANA");
  co_await m.walk(hana, 96, 86);
  hana->dir = UP;
  crateOpen = true;
  co_await m.wait(0.6f);
  co_await m.say("There are five tin hearts in the crate.");
  co_await m.say("I made five. I never told anyone why.", "HANA");
  taken = true; m.hearts(hana->x, hana->y - 14, 2, "#e0b040");
  co_await m.say("Not yet.", "HANA");
  co_await m.walk(hana, 78, H - 6);
  hana->visible = false;
  m.dark = 0.55f;
  co_await m.say("...", "GOMA");
  co_await m.wait(1.0f);
}

Task closingTime(Memory& m) {
  m.draw = [](Canvas& c, float) {
    wall(c, "#40202e", "#2a1220");
    tiles(c, 0, 16, W, 92, "#3a2e36", "#443640");
    stage(c, 48, 16, 64, 18);
    const P tb[4] = {{28, 56}, {132, 56}, {44, 80}, {116, 80}};
    for (const P& q : tb) table(c, q.first, q.second, q.first == 44);
    tableFour(c, 44, 80);
    // the office at the bottom, with the guard at the desk
    c.fill("#1a1418"); c.rect(0, 92, W, 2);
    c.fill("#2a2a34"); c.rect(56, 94, 48, 26);
    c.fill("#5a4a3a"); c.rect(64, 106, 32, 5);
    c.fill(rnd() < 0.9f ? "#6aff9a" : "#2a6a3a"); c.rect(74, 103, 6, 4);
    c.fill("#1a1418"); c.rect(0, 94, 56, 26); c.rect(104, 94, 56, 26);
    door(c, 72, 92);
    clockFace(c, 126, 7, 11);
  };
  m.solids = {{28 - 6, 50, 12, 7}, {126, 50, 12, 7}, {38, 74, 12, 7}, {110, 74, 12, 7}};
  m.bounds = {6, 20, W - 6, 88};
  Ent* p = m.player = m.add(new Ent(80, 48, MINT));
  Ent* parfait = m.add(new Ent(70, 46, PARFAIT));
  Ent* yuzu = m.add(new Ent(90, 46, YUZU));
  Ent* goma = m.add(new Ent(98, 50, GOMA));
  Ent* guard = m.add(new Ent(80, 104, GUARD)); guard->dir = UP;
  m.boxTop = true;
  co_await m.title("CLOSING TIME", "tonight");
  co_await m.say("Everyone, it's almost closing time. Positions!", "MINT");
  co_await m.all(m.walk(parfait, 80, 28), m.walk(yuzu, 14, 70, 40), m.walk(goma, 146, 76, 18));
  parfait->dir = yuzu->dir = goma->dir = DOWN;
  co_await m.say("I'll check the tables.", "MINT");
  co_await m.reach({nullptr, 52, 70}, 8);
  p->dir = LEFT;
  co_await m.say("TABLE FOUR: MR. PRYCE. SEATED.");
  co_await m.say("TABLE FOUR: MISS KUROSE. SEATED.");
  co_await m.reach({nullptr, 80, 68}, 8);
  p->dir = DOWN;
  co_await m.say("CLOSING TIME. ALL CUSTOMERS SEATED?");
  co_await m.wait(0.6f);
  co_await m.say("NO.");
  co_await m.say("1 CUSTOMER REMAINING.");
  Ent* four[] = {p, parfait, yuzu, goma};
  for (Ent* e : four) { e->dir = DOWN; e->glow = true; }
  float tune = m.play(JINGLE, 0.5f, 0.06f, TRI, 120);
  m.walk(p, 80, 84, 6); m.walk(parfait, 74, 40, 6); m.walk(yuzu, 30, 80, 6); m.walk(goma, 130, 84, 6);
  co_await m.wait(std::min(4.0f, tune));
  m.glitch(1.6f);
  co_await m.wait(1.6f);
}

// after the credits: months later, Brightwell clears the café out (the door to whatever comes next)
Task afterword(Memory& m, std::vector<Ent*> maids, std::vector<Ent*> others) {
  Ent *mint = maids[0], *parfait = maids[1], *yuzu = maids[2], *goma = maids[3];
  for (Ent* e : others) e->visible = false;
  m.player = nullptr; m.lights.clear();
  std::vector<P> T = {{28, 62}, {132, 62}, {40, 88}, {120, 88}};
  m.draw = [&](Canvas& c, float) {
    wall(c, "#8a7078", "#5a4048");
    tiles(c, 0, 16, W, H, "#9a8a8c", "#a89a9c");
    stage(c, 48, 16, 64, 18);
    for (const P& q : T) table(c, q.first, q.second);
    crate(c, 14, 96, 12); crate(c, 134, 98, 11); crate(c, 28, 102, 8);
    door(c, 72, H - 4);
    c.fill("rgba(255,240,200,0.3)"); c.rect(70, H - 22, 20, 22);  // daylight through the open front door
  };
  m.solids.clear();
  for (int i = 0; i < 4; i++) { Ent* e = maids[i]; e->x = 56 + i * 16; e->y = 52; e->dir = DOWN; e->glow = false; e->hop = 0; e->visible = true; }
  Ent* mover = m.add(new Ent(64, 80, MOVER));
  Ent* boss = m.add(new Ent(100, 80, FOREMAN));
  mover->dir = boss->dir = UP;
  m.dark = 0;
  co_await m.title("SPRING 2001", "Maple Street", 2.4f);
  co_await m.say("Four robot maids, all switched off. Where do these go?", "MOVER");
  boss->dir = LEFT;
  co_await m.say("Head office wants them cleaned up for the new place. Brightwell's Sunny Side Diner.", "FOREMAN");
  co_await m.say("And these little brass hearts in their chests?", "MOVER");
  co_await m.say("Not on the list. Leave 'em.", "FOREMAN");
  co_await m.walk(mover, 80, 64, 20);
  mover->dir = UP;
  for (Ent* e : maids) { m.hearts(e->x, e->y - 14, 1, "#e0b040"); co_await m.wait(0.35f); }
  mover->dir = DOWN;
  co_await m.say("...Finders keepers.", "MOVER");
  // out they go, one by one
  m.walk(boss, 80, H - 6, 22);
  m.walk(mover, 80, H - 6, 22);
  Ent* order[] = {parfait, yuzu, goma, mint};
  for (Ent* e : order) { m.walk(e, 80, H - 6, 18); co_await m.wait(0.7f); }
  co_await m.wait(1.2f);
  Ent* gone[] = {boss, mover, parfait, yuzu, goma};
  for (Ent* e : gone) e->visible = false;
  mint->dir = UP;  // the last one out stops at the door, and looks back
  co_await m.wait(0.6f);
  mint->glow = true; co_await m.wait(0.25f); mint->glow = false; co_await m.wait(0.4f); mint->glow = true; co_await m.wait(0.15f); mint->glow = false;
  mint->visible = false;
  co_await m.wait(0.8f);
  m.draw = [](Canvas& c, float) { c.fill("#000"); c.rect(0, 0, W, H); };
  co_await m.title("BRIGHTWELL'S SUNNY SIDE DINER", "opening soon \xc2\xb7 now hiring: night staff", 3.4f);
  m.play(slice(JINGLE, 7), 0.5f, 0.06f, TRI);
  co_await m.say("Somewhere across town, at 10:58, a small brass heart starts to play.");
}

// the true ending: 6 AM on Night 6 with the fifth tin heart. The song ends, everyone is waved goodbye
Task goodbye(Memory& m) {
  float dawn = 0;
  bool tableClear = false;
  std::vector<P> T = {{28, 62}, {132, 62}, {40, 88}, {120, 88}};
  m.draw = [&](Canvas& c, float) {
    bool lit = dawn > 0.5f;
    wall(c, lit ? "#c87890" : "#5a3040", lit ? "#7a3048" : "#3a1828");
    tiles(c, 0, 16, W, H, lit ? "#d8b4ba" : "#4a3a44", lit ? "#e8ccd0" : "#5a4852");
    stage(c, 48, 16, 64, 18);
    for (size_t i = 0; i < T.size(); i++) table(c, T[i].first, T[i].second, i == 2 && !tableClear);
    if (!tableClear) tableFour(c, 40, 88);
    door(c, 72, H - 4);
    if (lit) { c.fill("rgba(255,226,170,0.35)"); c.rect(70, H - 18, 20, 18); }  // morning through the front door
    clockFace(c, 126, 7, lit ? 6 : 11);
  };
  m.solids = tableSolids(T);
  m.bounds = {6, 20, W - 6, H - 5};
  Ent* g = m.player = m.add(new Ent(80, 74, GUARD)); g->dir = UP;
  Ent* mint = m.add(new Ent(80, 50, MINT));
  Ent* parfait = m.add(new Ent(64, 44, PARFAIT));
  Ent* yuzu = m.add(new Ent(96, 44, YUZU));
  Ent* goma = m.add(new Ent(110, 52, GOMA));
  std::vector<Ent*> maids = {mint, parfait, yuzu, goma};
  for (Ent* e : maids) { e->dir = DOWN; e->glow = true; }
  m.dark = 0.6f; m.light = 22;
  co_await m.title("6:00 AM", "the last bar", 2.6f);
  co_await m.say("(the fifth tin heart is warm in your hands)");
  co_await m.say("(you turn the key)");
  float sung = m.play(slice(JINGLE, 0, 7), 0.36f, 0.06f, SQUARE);
  for (Ent* e : maids) e->hop = 1;
  co_await m.wait(sung);
  for (Ent* e : maids) e->hop = 0;
  float last = m.play(slice(JINGLE, 7), 0.42f, 0.09f, TRI);  // the bar nobody has heard since the storm
  m.hearts(g->x, g->y - 14, 5, "#e0b040");
  co_await m.wait(last + 0.4f);
  for (Ent* e : maids) { e->glow = false; m.hearts(e->x, e->y - 14, 4); }
  m.play(MUSIC_BOX, 0.32f, 0.06f, TRI);
  dawn = 1; m.dark = 0;
  co_await m.say("...Closing time.", "MINT");
  co_await m.say("The song... it finished!", "PARFAIT");
  co_await m.say("Does that mean I can stop waiting by the door?", "YUZU");
  co_await m.say("...it's over?", "GOMA");
  // the ones who were seated get up from table four
  Ent* walter = m.add(new Ent(30, 92, WALTER));
  Ent* hana = m.add(new Ent(50, 92, HANA));
  walter->ghost = hana->ghost = 0;
  for (int i = 1; i <= 10; i++) { walter->ghost = hana->ghost = i * 0.07f; co_await m.wait(0.08f); }
  walter->dir = hana->dir = RIGHT;
  co_await m.say("Ha! Took you long enough, Mint.", "MR. PRYCE");
  co_await m.say("You stayed with them until the end. Thank you.", "HANA");
  tableClear = true;
  co_await m.say("Thank you for visiting Caf\xc3\xa9 Tin Heart.", "MINT");
  co_await m.say("Please come again.", "MINT");
  // everyone lines up by the door to wave goodbye
  co_await m.all(m.walk(mint, 60, 100, 30), m.walk(parfait, 60, 88, 30), m.walk(yuzu, 100, 100, 40), m.walk(goma, 100, 88, 24));
  mint->dir = parfait->dir = RIGHT; yuzu->dir = goma->dir = LEFT;
  m.walk(walter, 78, H - 6, 16); m.walk(hana, 82, H - 6, 16);
  co_await m.reach({nullptr, 80, H - 8}, 7);
  g->dir = UP;
  bool waving = true;
  auto waveFn = [&]() -> Task {
    int i = 0;
    while (waving) {
      for (int k = 0; k < 4; k++) maids[k]->hop = (i + k) % 2 ? 2 : 0;
      if (i % 3 == 0) m.hearts(80 + (rnd() - 0.5f) * 50, 90, 1);
      i++;
      co_await m.wait(0.3f);
    }
  };
  Task wave = waveFn();
  co_await m.say("(they wave goodbye)");
  walter->visible = hana->visible = false;
  co_await m.say("Bye-bye!", "YUZU");
  g->visible = false;
  co_await m.say("(the fifth tin heart is still warm in your pocket)");
  waving = false;
  co_await wave;
  for (Ent* e : maids) e->hop = 0;
  co_await m.wait(0.8f);
  // back to their places, and the lights go down one last time
  co_await m.all(m.walk(parfait, 72, 30, 20), m.walk(mint, 80, 32, 20), m.walk(yuzu, 88, 30, 24), m.walk(goma, 96, 32, 16));
  for (Ent* e : maids) e->dir = DOWN;
  for (int i = 0; i < 4; i++) { m.hearts(maids[i]->x, maids[i]->y - 14, 2); co_await m.wait(0.5f); }
  for (int i = 1; i <= 20; i++) { m.dark = i * 0.05f; co_await m.wait(0.08f); }
  co_await m.title("CAF\xc3\x89 TIN HEART", "closed \xc2\xb7 thank you for staying", 4.2f);
  co_await m.wait(0.8f);
  std::vector<Ent*> others = {g, walter, hana};
  co_await afterword(m, maids, others);
}
}  // namespace

// ======================================================================== the player
void Memory::reset() {
  audio.stopChips();
  waits.clear();
  for (auto it = frames.rbegin(); it != frames.rend(); ++it) it->destroy();
  frames.clear();
  ents.clear(); player = nullptr; draw = nullptr; top = nullptr;
}

void Memory::start(int night, std::function<void()> done) {
  current = this;
  if (!frames.empty()) reset();
  on = true; ended = false; finishing = false; onEnd = done;
  control = skate = false; bounds = {4, 16, W - 4, H - 3}; solids.clear();
  dark = 0; light = 20; lights.clear(); boxTop = false; t = 0;
  hasMarker = false; fade = 1; fadeTarget = 1; fadeSpeed = 1; glitchT = 0; parts.clear();
  typing = Typing(); titleOn = false; vx = vy = 0; hasGoal = false; stuckT = 0; autoT = 0; lastSum = 0;
  if (!tex) {
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W * 4, H * 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  memset(c.px, 0, sizeof c.px);
  switch (night) {
    case 1: script = opening(*this); break;
    case 2: script = dinnerRush(*this); break;
    case 3: script = storm(*this); break;
    case 4: script = lastDay(*this); break;
    case 5: script = closingTime(*this); break;
    default: script = goodbye(*this); break;
  }
}

void Memory::end() {
  if (!on || ended) return;
  ended = true; on = false;
  reset();
  current = nullptr;
  if (onEnd) { auto f = onEnd; onEnd = nullptr; f(); }
}

size_t Memory::letters() const {
  size_t n = 0;
  for (char ch : typing.full) if (((unsigned char)ch & 0xC0) != 0x80) n++;
  return n;
}

void Memory::advance() {
  if (!typing.on) return;
  size_t n = letters();
  if (typing.shown < n) { typing.shown = (float)n; return; }
  typing.on = false;
}

bool Memory::blocked(float x, float y) const {
  if (x < bounds.x0 || x > bounds.x1 || y < bounds.y0 || y > bounds.y1) return true;
  for (const Box& s : solids) if (x > s.x0 - 3 && x < s.x0 + s.x1 + 3 && y > s.y0 - 1 && y < s.y0 + s.y1 + 2) return true;
  return false;
}

void Memory::update(float dt) {
  // typing (a blip on every other letter)
  if (typing.on) {
    std::vector<size_t> starts;
    for (size_t i = 0; i < typing.full.size(); i++) if (((unsigned char)typing.full[i] & 0xC0) != 0x80) starts.push_back(i);
    size_t n = starts.size();
    if (typing.shown < n) {
      int before = (int)std::floor(typing.shown);
      typing.shown = std::min((float)n, typing.shown + dt * 45);
      if ((int)std::floor(typing.shown) != before && before % 2 == 0 && typing.full[starts[before]] != ' ') audio.blip(1 + (before % 3) * 0.06f);
    }
  }
  if (autoplay) {
    // test runs: read each line for a moment, walk straight to the marker (popping there if a wall is in the way)
    if (typing.on) { if (typing.shown >= letters()) { autoT += dt; if (autoT > 0.4f) { autoT = 0; advance(); } } else autoT = 0; }
    else if (control && hasMarker && player) {
      hasGoal = true; gx = marker.X(); gy = marker.Y();
      autoT += dt;
      if (autoT > 6) { player->x = gx; player->y = gy; autoT = 0; }
    } else autoT = 0;
  }
  // the player
  Ent* p = player;
  if (p && control && !typing.on) {
    float ix = 0, iy = 0;
    if ((held & B_LEFT) || lx < -0.3f) ix -= 1;
    if ((held & B_RIGHT) || lx > 0.3f) ix += 1;
    if ((held & B_UP) || ly < -0.3f) iy -= 1;
    if ((held & B_DOWN) || ly > 0.3f) iy += 1;
    if (ix != 0 || iy != 0) hasGoal = false;
    else if (hasGoal) {
      // feet go to the tapped spot (the sprite's y is its feet)
      float dx = gx - p->x, dy = gy - p->y, gd = std::hypot(dx, dy);
      if (gd < 1.5f || stuckT > 0.5f) { hasGoal = false; vx = vy = 0; }
      else { ix = dx / gd; iy = dy / gd; }
    }
    float n = std::hypot(ix, iy);
    if (n == 0) n = 1;
    if (skate) {
      vx += (ix / n) * 140 * dt; vy += (iy / n) * 140 * dt;
      vx *= 1 - dt * 1.6f; vy *= 1 - dt * 1.6f;
      float sp = std::hypot(vx, vy);
      if (sp > 60) { vx *= 60 / sp; vy *= 60 / sp; }
    } else { vx = (ix / n) * p->speed; vy = (iy / n) * p->speed; }
    float nx = p->x + vx * dt, ny = p->y + vy * dt, ox = p->x, oy = p->y;
    if (!blocked(nx, p->y)) p->x = nx; else vx *= -0.3f;
    if (!blocked(p->x, ny)) p->y = ny; else vy *= -0.3f;
    // walking into a wall toward a tap: give up on it after a moment
    if (hasGoal && std::hypot(p->x - ox, p->y - oy) < p->speed * dt * 0.2f) stuckT += dt; else stuckT = 0;
    p->walking = std::hypot(vx, vy) > 4;
    if (ix != 0 || iy != 0) p->dir = std::fabs(ix) > std::fabs(iy) ? (ix < 0 ? LEFT : RIGHT) : iy < 0 ? UP : DOWN;
  }
  // scripted walkers
  for (auto& up : ents) {
    Ent* e = up.get();
    if (!e->hasTarget) { if (e != p || !control) e->walking = false; continue; }
    float dx = e->tx - e->x, dy = e->ty - e->y, d = std::hypot(dx, dy), s = e->speed * dt;
    e->walking = true;
    e->dir = std::fabs(dx) > std::fabs(dy) ? (dx < 0 ? LEFT : RIGHT) : dy < 0 ? UP : DOWN;
    if (d <= s) { e->x = e->tx; e->y = e->ty; e->hasTarget = false; e->walking = false; }
    else { e->x += (dx / d) * s; e->y += (dy / d) * s; }
  }
  for (auto& q : parts) { q.y += q.vy * dt; q.life -= dt; }
  parts.erase(std::remove_if(parts.begin(), parts.end(), [](const Part& q) { return q.life <= 0; }), parts.end());
  if (fade != fadeTarget) {
    float s = fadeSpeed * dt;
    fade = std::fabs(fadeTarget - fade) <= s ? fadeTarget : fade + (fadeTarget > fade ? s : -s);
  }
  glitchT = std::fmax(0.0f, glitchT - dt);
}

void Memory::paint() {
  c.alpha = 1;
  if (!finishing) {
    c.set(0, 0, 0, 1); c.rect(0, 0, W, H);
    if (draw) draw(c, t);
    memcpy(bg, c.px, sizeof bg);
  } else memcpy(c.px, bg, sizeof bg);
  std::vector<Ent*> order;
  for (auto& e : ents) order.push_back(e.get());
  std::stable_sort(order.begin(), order.end(), [](Ent* a, Ent* b) { return a->y < b->y; });
  for (Ent* e : order) {
    if (!e->visible) continue;
    if (e->ghost < 1) { c.alpha = std::max(0.0f, e->ghost * (0.8f + 0.2f * std::sin(t * 5 + e->x))); drawPerson(c, *e, t); c.alpha = 1; }
    else drawPerson(c, *e, t);
  }
  for (auto& q : parts) heart(c, q.x, q.y, q.col);
  if (top && !finishing) top(c, t);
  if (dark > 0) {
    // black over everything but the pools of light (an even-odd fill: where two pools overlap it's dark again)
    std::vector<Light> pools = lights;
    if (player && player->visible) pools.push_back({player->x, player->y - 6, light});
    const float keep = 1 - dark;
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) {
        int inside = 0;
        for (auto& l : pools) { float dx = x + 0.5f - l.x, dy = y + 0.5f - l.y; if (dx * dx + dy * dy < l.r * l.r) inside++; }
        if (inside % 2) continue;
        uint8_t* q = &c.px[(y * W + x) * 4];
        for (int k = 0; k < 3; k++) q[k] = (uint8_t)(q[k] * keep + 0.5f);
      }
  }
  if (hasMarker && (int)std::floor(t * 3) % 2) {
    int mx = ri(marker.X()), my = ri(marker.Y()) - (marker.e ? 18 : 6);
    c.fill("#ffe14a"); c.rect(mx - 2, my, 5, 1); c.rect(mx - 1, my + 1, 3, 1); c.rect(mx, my + 2, 1, 1);
  }
  if (glitchT > 0) {
    static uint8_t row[W * 4];
    for (int i = 0; i < 6; i++) {
      int y = (int)std::floor(rnd() * H), h = 2 + (int)std::floor(rnd() * 8), dx = (int)std::floor((rnd() - 0.5f) * 24);
      h = std::min(h, H - y);
      for (int yy = y; yy < y + h; yy++) {
        memcpy(row, &c.px[yy * W * 4], W * 4);
        for (int x = 0; x < W; x++) { int sx = x - dx; if (sx >= 0 && sx < W) memcpy(&c.px[(yy * W + x) * 4], &row[sx * 4], 4); }
      }
    }
  }
  if (fade > 0) { c.set(0, 0, 0, fade); c.rect(0, 0, W, H); }
}

void Memory::frame(float dt, const Input& in, float tapX, float tapY) {
  if (!on) return;
  current = this;
  held = in.held; lx = in.lx; ly = in.ly;
  if (in.pressed & B_START) { end(); return; }
  if (in.pressed & (B_CROSS | B_CIRCLE)) advance();
  if (tapX >= 0) {
    if (typing.on) advance();
    else if (control) { hasGoal = true; gx = (tapX - Ui::X0) / Ui::W * W; gy = tapY / Ui::H * H; stuckT = 0; }
  }
  // a finger held on the screen keeps steering
  if (control && !typing.on && in.touches > 0) { hasGoal = true; gx = (in.tx[0] - Ui::X0) / Ui::W * W; gy = in.ty[0] / Ui::H * H; }
  dt = std::min(0.05f, dt);
  t += dt;
  update(dt);
  // resume the scripts whose waits are over (anything they start waiting on now is checked next frame)
  std::vector<std::pair<std::function<bool()>, std::coroutine_handle<>>> ready, keep;
  for (auto& w : waits) (w.first() ? ready : keep).push_back(w);
  waits.swap(keep);
  for (auto& w : ready) { w.second.resume(); if (!on) return; }
  // the script is over: fade out, then end
  if (script.done() && !finishing) { finishing = true; fadeTarget = 1; fadeSpeed = 1 / 0.6f; }
  if (finishing && fade >= 1) { end(); return; }
  paint();
}

void Memory::render(Ui& ui) {
  if (!on) return;
  // up 4x and onto the GPU, only when the picture changed
  uint32_t sum = 2166136261u;
  for (int i = 0; i < W * H; i++) { uint32_t v; memcpy(&v, &c.px[i * 4], 4); sum = (sum ^ v) * 16777619u; }
  if (sum != lastSum || big.empty()) {
    lastSum = sum;
    big.resize((size_t)W * 4 * H * 4);
    for (int y = 0; y < H; y++) {
      uint32_t* row = &big[(size_t)y * 4 * W * 4];
      for (int x = 0; x < W; x++) { uint32_t v; memcpy(&v, &c.px[(y * W + x) * 4], 4); row[x * 4] = row[x * 4 + 1] = row[x * 4 + 2] = row[x * 4 + 3] = v; }
      for (int k = 1; k < 4; k++) memcpy(row + k * W * 4, row, W * 4 * sizeof(uint32_t));
    }
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W * 4, H * 4, GL_RGBA, GL_UNSIGNED_BYTE, big.data());
  }
  const float U = Ui::U, X0 = Ui::X0, SW = Ui::W, SH = Ui::H;
  ui.rect(0, 0, 960, SH, V3(0, 0, 0));
  ui.image(tex, X0, 0, SW, SH);
  if (titleOn) {
    // .mem-title: 40% down, the sub line under it
    ui.text(FS_BIG, X0 + SW / 2, SH * 0.4f, titleText, rgb(0xf2ecd8), 1, AL_CENTER);
    if (!titleSub.empty()) ui.text(FS_SMALL, X0 + SW / 2, SH * 0.4f + 50 + 4 * U, titleSub, rgb(0xf4a6bb), 1, AL_CENTER);
  }
  if (typing.on) {
    // .mem-box: who's talking, the line typed out (a blinking arrow once it's all there)
    std::string shown;
    size_t n = 0, k = (size_t)std::floor(typing.shown), total = letters();
    for (size_t i = 0; i < typing.full.size(); i++) {
      if (((unsigned char)typing.full[i] & 0xC0) != 0x80) { if (n >= k) break; n++; }
      shown += typing.full[i];
    }
    if (k >= total && (int)std::floor(t * 3) % 2) shown += " \xe2\x96\xbc";
    const float bx = X0 + 12 * U, bw = SW - 24 * U, padX = U + 5 * U, padY = U + 3 * U;
    auto lines = ui.wrap(FS_SMALL, shown, bw - 2 * padX);
    const float lh = ui.px(FS_SMALL) * 1.1f, whoH = typing.who.empty() ? 0 : ui.px(FS_TINY) + 2 * U;
    const float bh = 2 * padY + whoH + std::max<size_t>(1, lines.size()) * lh;
    const float by = boxTop ? 6 * U : SH - 6 * U - bh;
    ui.rect(bx, by, bw, bh, rgb(0x0a060c), 0.88f);
    ui.frame(bx, by, bw, bh, U, rgb(0xf4a6bb));
    float y = by + padY;
    if (!typing.who.empty()) { ui.text(FS_TINY, bx + padX, y, typing.who, rgb(0xf4a6bb), 1, AL_LEFT, false); y += whoH; }
    for (auto& l : lines) { ui.text(FS_SMALL, bx + padX, y, l, rgb(0xf2ecd8), 1, AL_LEFT, false); y += lh; }
  }
  ui.text(FS_TINY, X0 + SW - 4 * U, SH - 1 * U - ui.px(FS_TINY), "START skip", rgb(0xf2ecd8), 0.45f, AL_RIGHT, false);
}
}  // namespace mem
