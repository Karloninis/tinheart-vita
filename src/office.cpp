#include "office.h"
#include "platform.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

static const float PI = 3.14159265f;
static const char* CRT_LINES[6] = {"HAVE A|NICE SHIFT", "PLEASE|STAY", "TABLE 4|SEATED", "IT IS|10:58", "5 HEARTS|4 MAIDS", "1 SEAT|LEFT"};

Flicker::Flicker(float c, float o) : next(2 + frand() * 6), calm(c), odds(o) {}
float Flicker::update(float dt, float t) {
  next -= dt;
  if (next <= 0) { burst = 0.15f + frand() * 0.7f * odds; next = 3 + frand() * 9 / odds; }
  float v = 1 - calm * (0.5f + 0.5f * std::sin(t * 113.0f)) - calm * frand();
  if (burst > 0) {
    burst -= dt;
    float p = frand();
    v *= p < 0.35f ? 0.08f : p < 0.6f ? 0.55f : 1;
  }
  value = v;
  return v;
}

void Office::Shutter::update(float dt) {
  if (closed) {
    v -= 14 * dt;
    y += v * dt;
    if (y <= 0) { y = 0; v = std::fabs(v) > 1.2f ? -v * 0.18f : 0; }
  } else {
    v = 0;
    y = std::fmin(SHUTTER_OPEN_Y, y + 3.2f * dt);
  }
  if (!e) return;
  e->pos.y = y;
  hitT = std::fmax(0.0f, hitT - dt);
  e->pos.x = baseX + (hitT > 0 ? std::sin(hitT * 70) * hitAmp * (hitT / 0.5f) : 0);
}

void Office::bind(Scene& sc) {
  s = &sc;
  const char* side[2] = {"left", "right"};
  for (int i = 0; i < 2; i++) {
    std::string sd = side[i];
    sh[i].e = sc.entity("shutter_" + sd);
    if (sh[i].e) sh[i].baseX = sh[i].e->pos.x;
    hallFix[i] = sc.material("hallfix_" + sd);
    btnDoor[i] = sc.material("btn_door_" + sd);
    btnLight[i] = sc.material("btn_light_" + sd);
    hall[i] = sc.light("hall_" + sd);
  }
  fan = sc.entity("fan"); blinds = sc.entity("blinds");
  hourHand = sc.entity("clock_hour"); minHand = sc.entity("clock_min"); secHand = sc.entity("clock_sec");
  windowFace = sc.entity("window_face");
  bulbMat = sc.material("bulb"); ledMat = sc.material("led_phone");
  leds[0] = sc.material("led_cams"); leds[1] = sc.material("led_lights"); leds[2] = sc.material("led_doors");
  btnBlinds = sc.material("btn_blinds"); btnReset = sc.material("btn_reset");
  ambient = sc.light("ambient"); bulb = sc.light("bulb"); lamp = sc.light("lamp"); screen = sc.light("screen");
  // cafe.ts room lights: base intensity, and whether they flicker (the dining hall, kitchen and both halls do)
  const float base[8] = {4.0f, 3.0f, 2.8f, 3.2f, 2.3f, 2.8f, 2.4f, 2.4f};
  const bool flick[8] = {false, true, false, true, false, false, true, true};
  for (int i = 0; i < 8; i++) {
    char n[16];
    snprintf(n, sizeof n, "cafe_%d", i);
    CafeLight c;
    c.l = sc.light(n);
    snprintf(n, sizeof n, "cafefix_%d", i);
    c.fix = sc.material(n);
    c.base = base[i]; c.flickers = flick[i];
    c.next = flick[i] ? 1 + frand() * 4 : 1e9f; c.burst = 0;
    c.col = c.l ? c.l->color : V3(1, 1, 1);
    if (c.l) cafe.push_back(c);
  }
  poster = sc.material("poster");
  crtTex[0] = sc.texture("screen_0"); crtTex[1] = sc.texture("screen_1");
  // the CRTs' logo sprite and words (tools/export/crt.py)
  std::vector<uint8_t> d = plat::readFile("assets/crt.bin");
  if (d.size() > 12 && !std::memcmp(d.data(), "CRT1", 4)) {
    const uint8_t* p = d.data() + 4;
    const uint8_t* end = d.data() + d.size();
    auto u16 = [&]() { uint16_t v = 0; if (p + 2 <= end) std::memcpy(&v, p, 2); p += 2; return (int)v; };
    logo.w = u16(); logo.h = u16(); logo.ox = u16(); logo.oy = u16();
    size_t n = (size_t)logo.w * logo.h * 4;
    if (p + n <= end) { logo.px.assign(p, p + n); p += n; }
    int ns = u16();
    for (int i = 0; i < ns && p < end; i++) {
      int len = *p++;
      std::string str((const char*)p, len);
      p += len;
      Sprite w;
      w.w = u16(); w.h = u16();
      size_t m = (size_t)w.w * w.h;
      if (p + m > end) break;
      w.px.assign(p, p + m);
      p += m;
      words.push_back({str, w});
    }
  } else plat::log("office: no assets/crt.bin (the desk screens stay still)");
  int missing = !sh[0].e + !sh[1].e + !fan + !blinds + !hourHand + !minHand + !bulb + !lamp + !ambient;
  plat::log("office bound (%d parts missing), %d cafe lights", missing, (int)cafe.size());
}

void Office::powerOut() {
  if (isFailing()) return;
  dying = 2.4f;
  for (int i = 0; i < 2; i++) { setDoor(i, false); hallOn[i] = false; }
  blindsClosed = false;
}

void Office::reset() {
  dying = 0; dead = false; power = 1; fanSpeed = 8.5f;
  clockHours = 0; handHours = 0;
  blindsClosed = false; blindsAmt = 0; fault = -1; rebooting = false; faceT = 0;
  for (int i = 0; i < 2; i++) { setDoor(i, false); hallOn[i] = false; }
}

void Office::setNight(int n) {
  int i = std::min(std::max(n, 1), 6) - 1;
  if (poster && i < (int)s->posters.size()) poster->tex = s->posters[i];
  crtLine = CRT_LINES[i]; crtT = 0; crtNext = 12 + frand() * 12;
}

void Office::update(float dt, float t) {
  // power failure: stutter, then dark
  if (dying > 0) {
    dying -= dt;
    power = frand() < 0.45f ? 0.04f : std::fmax(0.0f, dying / 2.4f) * (0.5f + frand() * 0.5f);
    if (dying <= 0) { dying = 0; dead = true; power = 0; }
  }
  // (1.0.6) the fan loses its power the moment the lights start to go, and coasts to a stop in about a second and a half
  if (isFailing()) fanSpeed = std::fmax(0.0f, fanSpeed - dt * 5.5f);
  // fan + bulb
  fanYaw += dt * fanSpeed;
  if (fan) fan->quat = quatEuler(std::sin(t * 8.5f) * 0.012f * (fanSpeed / 8.5f), fanYaw, 0, "XYZ");
  float fb = bulbFlicker.update(dt, t) * power;
  if (bulb) bulb->intensity = 5.2f * fb;
  if (bulbMat) bulbMat->color = V3(1, 0.89f, 0.66f) * (0.15f + 0.85f * fb);
  if (lamp) lamp->intensity = 1.4f * power * (0.97f + 0.03f * frand());
  if (ambient) ambient->intensity = 1.0f * (0.25f + 0.75f * power);
  for (int i = 0; i < 2; i++) {
    bool on = hallOn[i] && power > 0;
    float f = on ? hallFlicker[i].update(dt, t) : 0;
    if (hall[i]) hall[i]->intensity = 5.0f * f;
    if (hallFix[i]) hallFix[i]->color = V3(0.95f, 0.93f, 0.85f) * (on ? 0.3f + 0.7f * f : 0.08f);
    sh[i].update(dt);
    bool live = !isFailing();
    if (btnDoor[i]) btnDoor[i]->emissive = V3(sh[i].closed && live ? 0.55f : 0, 0, 0);
    if (btnLight[i]) btnLight[i]->emissive = hallOn[i] && live ? V3(0.5f, 0.48f, 0.38f) : V3(0, 0, 0);
  }
  // blinds roll down fast, up slower
  blindsAmt = clampf(blindsAmt + (blindsClosed ? dt * 3 : -dt * 1.8f), 0, 1);
  if (blinds) blinds->scale.y = std::fmax(0.001f, blindsAmt);
  bool live = !isFailing(), blink = (int)std::floor(t * 4) % 2 == 0;
  if (btnBlinds) btnBlinds->emissive = blindsClosed && live ? V3(0.45f, 0.36f, 0) : V3(0, 0, 0);
  if (btnReset) btnReset->emissive = fault >= 0 && blink && live ? V3(0.5f, 0, 0) : V3(0, 0, 0);
  for (int i = 0; i < 3; i++) {
    if (!leds[i]) continue;
    V3& c = leds[i]->color;
    if (power < 0.3f) c = V3(0.05f, 0.05f, 0.05f);
    else if (fault == i) c = rebooting ? V3(blink ? 1 : 0.2f, blink ? 0.8f : 0.15f, 0) : V3(blink ? 1 : 0.15f, 0.05f, 0.05f);
    else c = V3(0.1f, 0.9f, 0.2f);
  }
  faceT = std::fmax(0.0f, faceT - dt);
  if (windowFace) windowFace->visible = faceT > 0 && blindsAmt <= 0.97f;
  // the wall clock: the minute hand ticks each in-game minute; stopped, the hands race round to 10:58
  const float STOP = 10 + 58.0f / 60;
  if (clockHours >= 0) handHours = std::floor(clockHours * 60) / 60;
  else if (handHours != STOP) {
    float left = std::fmod(std::fmod(STOP - handHours, 12.0f) + 12.0f, 12.0f);
    handHours = left <= dt * 4 ? STOP : std::fmod(handHours + dt * 4, 12.0f);
  }
  float hh = std::fmod(std::fmod(handHours, 12.0f) + 12.0f, 12.0f), mins = std::fmod(hh, 1.0f) * 60;
  if (hourHand) hourHand->quat = quatEuler(0, 0, -(hh / 12) * PI * 2, "XYZ");
  if (minHand) minHand->quat = quatEuler(0, 0, -(std::round(mins) / 60) * PI * 2, "XYZ");
  bool stopped = clockHours < 0 && handHours == STOP;
  if (secHand) {
    secHand->visible = stopped;
    if (stopped) secHand->quat = quatEuler(0, 0, -(((int)std::floor(t) % 2 == 0 ? 58 : 59) / 60.0f) * PI * 2 + (frand() < 0.02f ? 0.05f : 0), "XYZ");
  }
  // answering machine LED
  bool ledOn = (int)std::floor(t * 1.6f) % 2 == 0 && power > 0.5f;
  if (ledMat) ledMat->color = ledOn ? V3(1, 0.12f, 0.12f) : V3(0.15f, 0.02f, 0.02f);
  // the left CRT flashes tonight's line for a moment every so often; both screens redraw at 12 fps
  crtNext -= dt; crtT = std::fmax(0.0f, crtT - dt);
  if (crtNext <= 0) { crtNext = 18 + frand() * 22; crtT = 1.4f; }
  screenTimer -= dt;
  if (screenTimer <= 0 && !logo.px.empty()) {
    screenTimer = 1.0f / 12;
    for (int k = 0; k < 2; k++) {
      if (power > 0.3f) { if (k == 0) drawCamScreen(t); else drawSaverScreen(t); }
      else std::memset(crtPx, 0, sizeof crtPx);
      if (power <= 0.3f) for (int i = 0; i < 64 * 48; i++) crtPx[i * 4 + 3] = 255;
      uploadScreen(k);
    }
  }
  if (screen) screen->intensity = 0.5f * power * (0.85f + 0.15f * frand());
  // the café's room lights (cafe.ts update)
  for (CafeLight& c : cafe) {
    c.next -= dt;
    if (c.next <= 0) { c.burst = 0.1f + frand() * 0.6f; c.next = 2 + frand() * 7; }
    float k = 1;
    if (c.burst > 0) { c.burst -= dt; k = frand() < 0.4f ? 0.05f : frand() < 0.5f ? 0.5f : 1; }
    c.l->intensity = c.base * k * power;
    if (c.fix) c.fix->color = c.col * (0.12f + 0.88f * k * power);
  }
}

// ---------------------------------------------------------------- the desk CRTs (office.ts drawCamScreen / drawSaverScreen)
const Office::Sprite* Office::word(const std::string& w) const {
  for (auto& e : words) if (e.first == w) return &e.second;
  return nullptr;
}
namespace {
inline void blend(uint8_t* d, float r, float g, float b, float a) {
  d[0] = (uint8_t)(d[0] + (r - d[0]) * a + 0.5f); d[1] = (uint8_t)(d[1] + (g - d[1]) * a + 0.5f); d[2] = (uint8_t)(d[2] + (b - d[2]) * a + 0.5f);
}
void fillRect(uint8_t* px, int x, int y, int w, int h, float r, float g, float b, float a) {
  for (int yy = std::max(0, y); yy < std::min(48, y + h); yy++)
    for (int xx = std::max(0, x); xx < std::min(64, x + w); xx++) blend(px + (yy * 64 + xx) * 4, r, g, b, a);
}
}  // namespace

void Office::drawCamScreen(float t) {
  uint8_t* px = crtPx;
  for (int i = 0; i < 64 * 48; i++) {
    float v = 20 + frand() * 50;
    px[i * 4] = (uint8_t)(v * 0.7f + 0.5f); px[i * 4 + 1] = (uint8_t)(v + 0.5f); px[i * 4 + 2] = (uint8_t)(v * 0.8f + 0.5f); px[i * 4 + 3] = 255;
  }
  float bar = std::fmod(t * 18, 60.0f) - 6;
  fillRect(px, 0, (int)std::floor(bar), 64, 5, 200, 255, 210, 0.12f);
  auto text = [&](const std::string& w, int x, int y, float r, float g, float b) {
    const Sprite* sp = word(w);
    if (!sp) return;
    for (int yy = 0; yy < sp->h; yy++)
      for (int xx = 0; xx < sp->w; xx++) {
        int X = x + xx, Y = y + yy;
        uint8_t c = sp->px[yy * sp->w + xx];
        if (c && X >= 0 && X < 64 && Y >= 0 && Y < 48) blend(px + (Y * 64 + X) * 4, r, g, b, c / 255.0f);
      }
  };
  if (crtT > 0 && !crtLine.empty()) {
    fillRect(px, 0, 0, 64, 48, 0, 0, 0, 0.6f);
    bool white = frand() < 0.15f;
    size_t bar2 = crtLine.find('|');
    std::string a = crtLine.substr(0, bar2), b = bar2 == std::string::npos ? "" : crtLine.substr(bar2 + 1);
    int i = 0;
    for (const std::string& l : {a, b}) {
      if (const Sprite* sp = word(l)) text(l, (int)std::lround(32 - sp->w / 2.0f), 12 + i * 13, white ? 255 : 255, white ? 255 : 90, white ? 255 : 90);
      i++;
    }
    return;
  }
  text("CAM SYS", 3, 3, 0xb8, 0xff, 0xc8);
  if ((int)std::floor(t * 2) % 2) text("STANDBY", 3, 34, 0xb8, 0xff, 0xc8);
  fillRect(px, 56, 4, 4, 4, 255, 0x30, 0x30, 1);
}

void Office::drawSaverScreen(float t) {
  uint8_t* px = crtPx;
  for (int i = 0; i < 64 * 48; i++) { px[i * 4] = 6; px[i * 4 + 1] = 6; px[i * 4 + 2] = 12; px[i * 4 + 3] = 255; }
  float x = 18 + std::fabs(std::fmod(t * 9, 56.0f) - 28), y = 14 + std::fabs(std::fmod(t * 6, 40.0f) - 20);
  int dx = (int)std::lround(x) - logo.ox, dy = (int)std::lround(y) - logo.oy;
  for (int yy = 0; yy < logo.h; yy++)
    for (int xx = 0; xx < logo.w; xx++) {
      const uint8_t* s4 = &logo.px[(yy * logo.w + xx) * 4];
      int X = xx + dx, Y = yy + dy;
      if (s4[3] && X >= 0 && X < 64 && Y >= 0 && Y < 48) blend(px + (Y * 64 + X) * 4, s4[0], s4[1], s4[2], s4[3] / 255.0f);
    }
  for (int yy = 0; yy < 48; yy += 2) fillRect(px, 0, yy, 64, 1, 255, 255, 255, 0.06f);
}

void Office::uploadScreen(int which) {
  int ti = crtTex[which];
  if (ti < 0) return;
  const Texture& tx = s->textures[ti];
  if (tx.w != 64 || tx.h != 48) return;
  static uint8_t flipped[64 * 48 * 4];
  for (int y = 0; y < 48; y++) std::memcpy(flipped + y * 64 * 4, crtPx + (47 - y) * 64 * 4, 64 * 4);  // three's flipY
  glBindTexture(GL_TEXTURE_2D, tx.id);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 64, 48, GL_RGBA, GL_UNSIGNED_BYTE, flipped);
}
