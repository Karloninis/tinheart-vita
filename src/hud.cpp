#include "hud.h"
#include <cmath>
#include <cstdio>

namespace {
const float U = Ui::U, X0 = Ui::X0, W = Ui::W, H = Ui::H, R = Ui::X0 + Ui::W;
float lineH(const Ui& ui, int size) { return (float)ui.px(size) + 2; }

struct Box { float x0, z0, x1, z1; };
// cafe.ts ROOMS, the two vestibules outside the office doors, and the office (office.ts ROOM)
const Box ROOMS[] = {
    {-3.91f, -11.3f, -2.61f, -2.16f}, {2.61f, -11.3f, 3.91f, -2.16f}, {-2.45f, -7.0f, 2.45f, -2.46f}, {-2.45f, -11.3f, 2.45f, -7.16f},
    {-7.2f, -10.6f, -4.07f, -7.2f}, {4.07f, -10.6f, 7.2f, -7.2f}, {-6.5f, -14.2f, -2.61f, -11.46f}, {2.61f, -14.2f, 6.5f, -11.46f},
    {-4.06f, -2.0f, -2.36f, 0}, {2.36f, -2.0f, 4.06f, 0},
};
const Box OFFICE_BOX = {-2.2f, -2.3f, 2.2f, 1.4f};
// the room each camera watches, in CAMS order (stage, dining, reception, kitchen, dressing, lane, west hall, east hall)
const int CAM_ROOM_BOX[8] = {3, 2, 4, 7, 5, 6, 0, 1};
}  // namespace

V3 rgb(int hex) { return V3(((hex >> 16) & 255) / 255.0f, ((hex >> 8) & 255) / 255.0f, (hex & 255) / 255.0f); }

// ======================================================================== GameHud
void GameHud::update(const Night& n) {
  clock = n.clockLabel();
  char b[32];
  snprintf(b, sizeof b, "Night %d", n.cfg.night);
  nightLabel = b;
  power = (int)std::ceil(n.power);
  usage = n.usage;
}

void GameHud::draw(Ui& ui, float t) {
  if (visible) {
    ui.text(FS_BIG, R - 8 * U, 6 * U, clock, rgb(0xf2ecd8), 1, AL_RIGHT);
    ui.text(FS_SMALL, R - 8 * U, 27 * U, nightLabel, rgb(0xc8c0aa), 1, AL_RIGHT);
    char b[48];
    snprintf(b, sizeof b, "Power left: %d%%", power);
    ui.text(FS_MID, X0 + 8 * U, H - 26 * U - 30, b, power <= 15 ? rgb(0xff5a5a) : rgb(0xf2ecd8));
    float y = H - 13 * U - 30;
    ui.text(FS_MID, X0 + 8 * U, y, "Usage:", rgb(0xf2ecd8));
    float x = X0 + 8 * U + ui.width(FS_MID, "Usage: ");
    for (int i = 0; i < 5; i++) {
      float bx = x + U + i * 6 * U, by = y + (30 - 9 * U) / 2;
      V3 c = i < usage ? (i < 2 ? rgb(0x6be06b) : i < 3 ? rgb(0xf0d24a) : rgb(0xff4a4a)) : rgb(0x1b1b1f);
      ui.rect(bx, by, 5 * U, 9 * U, V3(0, 0, 0));
      ui.rect(bx + U, by + U, 3 * U, 7 * U, c);
    }
  }
  if (heartOn) {
    float a = 0.775f + 0.225f * std::cos(t * 6.2831853f / 1.1f);
    ui.text(FS_SMALL, X0 + 8 * U, H - 42 * U - 22, "\xe2\x99\xa5 the fifth heart", rgb(0xff8aa8), a);
  }
  if (!center.empty()) ui.text(FS_LARGE, X0 + W / 2, H * 0.36f, center, rgb(0xf2ecd8), 1, AL_CENTER);
  if (!sub.empty()) {
    auto lines = ui.wrap(FS_SMALL, sub, W - 40);
    for (size_t i = 0; i < lines.size(); i++) ui.text(FS_SMALL, X0 + W / 2, H * 0.54f + i * lineH(ui, FS_SMALL), lines[i], rgb(0xc8c0aa), 1, AL_CENTER);
  }
  if (!alertText.empty()) {
    float bw = 180 * U, bx = X0 + (W - bw) / 2, by = 7 * U, lh = lineH(ui, FS_SMALL);
    auto lines = ui.wrap(FS_SMALL, alertText, bw - 8);
    float bh = lines.size() * lh + 4 * U;
    if (good) { ui.rect(bx, by, bw, bh, rgb(0x5a1432), 0.75f); ui.frame(bx, by, bw, bh, U, rgb(0xf4a6bb)); }
    else ui.rect(bx, by, bw, bh, rgb(0x0a0406), 0.6f);
    for (size_t i = 0; i < lines.size(); i++)
      ui.text(FS_SMALL, X0 + W / 2, by + 2 * U + i * lh, lines[i], good ? rgb(0xffd6e6) : rgb(0xff6a5a), 1, AL_CENTER);
  }
}

// ======================================================================== CamMapUI
void CamMapUI::init(const Scene& s) {
  for (const CamDef& c : s.cams) names.push_back(c.name);
  // the face that flashes on a feed (camMap.ts draws it on an 80x60 canvas)
  face.assign(80 * 60 * 3, 0);
  for (int y = 0; y < 60; y++)
    for (int x = 0; x < 80; x++) {
      float px = x + 0.5f, py = y + 0.5f;
      int r = 0, g = 0, b = 0;
      auto in = [&](float cx, float cy, float rx, float ry) { float dx = (px - cx) / rx, dy = (py - cy) / ry; return dx * dx + dy * dy <= 1; };
      if (in(40, 32, 20, 24)) { r = 0xd8; g = 0xd0; b = 0xd4; }
      if (in(32, 26, 4, 6) || in(48, 26, 4, 6)) r = g = b = 0;
      if ((x == 31 || x == 32 || x == 47 || x == 48) && (y == 25 || y == 26)) r = g = b = 255;
      float dx = px - 40, dy = py - 38, d = std::sqrt(dx * dx + dy * dy), a = std::atan2(dy, dx);
      if (std::fabs(d - 9) <= 1 && a >= 0.15f && a <= 3.14159265f - 0.15f) { r = 0x22; g = 0; b = 0; }
      uint8_t* f = &face[(y * 80 + x) * 3];
      f[0] = (uint8_t)r; f[1] = (uint8_t)g; f[2] = (uint8_t)b;
    }
}

void CamMapUI::camCenter(int i, float& cx, float& cz) const {
  const Box& b = ROOMS[CAM_ROOM_BOX[i]];
  bool hall = i >= 6;
  cx = (b.x0 + b.x1) / 2; cz = (b.z0 + b.z1) / 2 + (hall ? 2.2f : 0);
}

int CamMapUI::hitCam(float x, float y) const {
  for (int i = 0; i < 8; i++) {
    float cx, cz;
    camCenter(i, cx, cz);
    if (x >= wx(cx - 1.5f) && x <= wx(cx + 1.5f) && y >= wz(cz - 1.15f) && y <= wz(cz + 1.15f)) return i;
  }
  return -1;
}
bool CamMapUI::hitPA(float x, float y) const { return x >= mapX() && x <= MAP_RIGHT && y >= mapY() - 7 * U - 28 && y <= mapY() - 7 * U; }
bool CamMapUI::hitBar(float x, float y) const {
  float bx = X0 + 0.3f * W, bw = 0.4f * W, bh = 9 * U, by = H - 2 * U - bh;
  return x >= bx && x <= bx + bw && y >= by - bh && y <= H;
}

void CamMapUI::draw(Ui& ui, float anim, bool viewing, int cam, float t, bool barEnabled, const Info& info, float dt) {
  // the tablet frame sliding up (and down)
  if (anim > 0 && !viewing) {
    float fx = X0 + 0.06f * W, fw = 0.88f * W, fh = 0.96f * H, fy = 0.04f * H + (1 - anim) * 1.05f * fh;
    float b = 3 * U;
    ui.rect(fx, fy, fw, fh, rgb(0x3a3d42));
    const int N = 12;
    V3 top = rgb(0x26282c), bot = rgb(0x121316);
    for (int i = 0; i < N; i++) {
      float k = (i + 0.5f) / N;
      ui.rect(fx + b, fy + b + (fh - b) * i / N, fw - 2 * b, (fh - b) / N + 1, top * (1 - k) + bot * k);
    }
  }
  if (viewing) {
    const V3 cream = rgb(0xe8f0e0);
    char label[64];
    snprintf(label, sizeof label, "CAM %02d %s", cam + 1, cam < (int)names.size() ? names[cam].c_str() : "");
    ui.text(FS_MID, X0 + 10 * U, 40 * U, label, cream);
    if ((int)std::floor(t * 1.5f) % 2) ui.text(FS_SMALL, X0 + 10 * U, 53 * U, "\xe2\x97\x8f REC", rgb(0xff4040));
    if (info.hasPatience && !info.camsDown) {
      // ten cells of patience left: they empty while nobody watches her
      int left = 10 - std::min(10, (int)std::lround(info.patience * 10));
      bool low = left <= 3;
      V3 col = low ? rgb(0xff6a5a) : rgb(0x9fe8b0);
      float y = 64 * U;
      ui.text(FS_SMALL, X0 + 10 * U, y, "MINT'S PATIENCE", col);
      float x = X0 + 10 * U + ui.width(FS_SMALL, "MINT'S PATIENCE ");
      for (int i = 0; i < 10; i++) ui.rect(x + U + i * 5 * U, y + (22 - 6 * U) / 2, 4 * U, 6 * U, i < left ? col : rgb(0x9fe8b0), i < left ? 1.0f : 0.18f);
    }
    if (info.camsDown) {
      float cx = (X0 + mapX()) / 2;
      ui.text(FS_BIG, cx, H * 0.4f, "SYSTEM FAILURE", rgb(0xff5a4a), 1, AL_CENTER);
      ui.text(FS_SMALL, cx, H * 0.4f + 50, "press \xe2\x96\xb2 RESET on the breaker box", rgb(0xf2ecd8), 1, AL_CENTER);
    } else {
      // the jingle button over the map
      float bx = mapX(), bw = MAP_W, bh = 28, by = mapY() - 7 * U - bh;
      bool off = info.paCooldown > 0;
      ui.rect(bx, by, bw, bh, rgb(0x28141e), 0.75f);
      ui.frame(bx, by, bw, bh, U, off ? rgb(0x5a5048) : rgb(0xf4a6bb));
      char pa[64];
      if (off) snprintf(pa, sizeof pa, "\xe2\x99\xaa PA  recharging %ds", (int)std::ceil(info.paCooldown));
      else snprintf(pa, sizeof pa, "\xc3\x97 \xe2\x99\xaa PLAY JINGLE HERE");
      ui.text(FS_SMALL, bx + bw / 2, by + 3, pa, off ? rgb(0x8a8478) : rgb(0xf2ecd8), 1, AL_CENTER);
    }
    // the map
    float mx = mapX(), my = mapY(), mw = MAP_W, mh = mapH();
    ui.rect(mx, my, mw, mh, V3(0, 0, 0), 0.35f);
    ui.frame(mx, my, mw, mh, U, rgb(0xdcf0e6), 0.35f);
    auto room = [&](const Box& b, bool you) {
      float x0 = wx(b.x0), y0 = wz(b.z0), x1 = wx(b.x1), y1 = wz(b.z1);
      ui.rect(x0, y0, x1 - x0, y1 - y0, you ? rgb(0xf0c878) : rgb(0xdcf0e6), you ? 0.18f : 0.07f);
      ui.frame(x0, y0, x1 - x0, y1 - y0, 2, rgb(0xdcf0e6), 0.7f);
    };
    for (const Box& b : ROOMS) room(b, false);
    room(OFFICE_BOX, true);
    ui.text(FS_TINY, wx(0), wz(-0.2f) - 14, "YOU", rgb(0xf0d28a), 1, AL_CENTER, false);
    for (int i = 0; i < 8; i++) {
      float cx, cz;
      camCenter(i, cx, cz);
      float x0 = wx(cx - 1.25f), y0 = wz(cz - 0.6f), w = 2.5f * S(), h = 1.2f * S();
      ui.rect(x0, y0, w, h, i == cam ? rgb(0x5a8a3a) : rgb(0x1c1f22));
      ui.frame(x0, y0, w, h, 2, rgb(0xcfe8dc));
      char l[16];
      snprintf(l, sizeof l, "CAM %d", i + 1);
      if (ui.width(FS_TINY, l) > w - 4) snprintf(l, sizeof l, "CAM%d", i + 1);
      ui.text(FS_TINY, wx(cx), y0 + (h - 18) / 2, l, rgb(0xcfe8dc), 1, AL_CENTER, false);
    }
    // a face on the feed for a split second (a scare)
    if (glitchT > 0) {
      float pw = W / 80.0f, ph = H / 60.0f;
      for (int y = 0; y < 60; y++)
        for (int x = 0; x < 80;) {
          const uint8_t* f = &face[(y * 80 + x) * 3];
          int run = 1;
          while (x + run < 80 && !std::memcmp(f, &face[(y * 80 + x + run) * 3], 3)) run++;
          if (f[0] | f[1] | f[2]) ui.rect(X0 + x * pw, y * ph, run * pw + 0.5f, ph + 0.5f, V3(f[0] / 255.0f, f[1] / 255.0f, f[2] / 255.0f), 0.85f);
          x += run;
        }
    }
  }
  glitchT = std::fmax(0.0f, glitchT - dt);
  if (barEnabled) {
    float bx = X0 + 0.3f * W, bw = 0.4f * W, bh = 9 * U, by = H - 2 * U - bh;
    ui.rect(bx, by, bw, bh, rgb(0xe6e6dc), 0.08f);
    ui.frame(bx, by, bw, bh, U, rgb(0xe6e6dc), 0.45f);
    ui.text(FS_TINY, bx + bw / 2, by + (bh - 18) / 2, "\xe2\x96\xb2   \xe2\x96\xb3 CAMERAS   \xe2\x96\xb2", rgb(0xe6e6dc), 0.75f, AL_CENTER, false);
  }
}

// ======================================================================== CallBox
void CallBox::draw(Ui& ui) {
  if (!on) return;
  // MUTE CALL, top left
  const char* mute = "MUTE CALL (SELECT)";
  muteX = X0 + 8 * U; muteY = 8 * U; muteW = ui.width(FS_SMALL, mute) + 8 * U; muteH = 26;
  ui.rect(muteX, muteY, muteW, muteH, V3(0, 0, 0), 0.5f);
  ui.frame(muteX, muteY, muteW, muteH, U, rgb(0xc8c0aa));
  ui.text(FS_SMALL, muteX + 4 * U, muteY + 2, mute, rgb(0xf2ecd8));
  if (between && text.empty()) return;
  float x0 = X0 + 100 * U, x1 = tablet ? CamMapUI::mapX() - 6 * U : R - 10 * U, pad = 6 * U;
  std::string shown = text.substr(0, (size_t)std::ceil(text.size() * std::min(1.0f, frac)));
  auto lines = ui.wrap(FS_SMALL, shown, x1 - x0 - 2 * pad);
  float lh = lineH(ui, FS_SMALL);
  float h = std::max(26 * U, 4 * U + 18 + 2 * U + lines.size() * lh + 4 * U);
  float y0 = H - 15 * U - h;
  ui.rect(x0, y0, x1 - x0, h, rgb(0x0a080e), 0.82f);
  ui.frame(x0, y0, x1 - x0, h, U, rgb(0xf4a6bb));
  ui.text(FS_TINY, x0 + pad, y0 + 4 * U, "\xe2\x98\x8e DEAN \xc2\xb7 voicemail", rgb(0xf4a6bb), 1, AL_LEFT, false);
  for (size_t i = 0; i < lines.size(); i++) ui.text(FS_SMALL, x0 + pad, y0 + 4 * U + 18 + 2 * U + i * lh, lines[i], rgb(0xf2ecd8), 1, AL_LEFT, false);
}

// ======================================================================== IntroCard
void IntroCard::draw(Ui& ui) {
  if (!on) return;
  float a = t < 2.1f ? 1 : std::fmax(0.0f, 1 - (t - 2.1f) / 0.9f);
  ui.rect(X0, 0, W, H, V3(0, 0, 0), a);
  ui.text(FS_LARGE, X0 + W / 2, 96 * U, "12:00 AM", rgb(0xf2ecd8), a, AL_CENTER, false);
  ui.text(FS_MID, X0 + W / 2, 122 * U, night, rgb(0xc8c0aa), a, AL_CENTER, false);
  if (!tip.empty()) {
    auto lines = ui.wrap(FS_SMALL, tip, W - 60);
    for (size_t i = 0; i < lines.size(); i++) ui.text(FS_SMALL, X0 + W / 2, 146 * U + i * lineH(ui, FS_SMALL), lines[i], rgb(0xf4a6bb), a, AL_CENTER, false);
  }
}

// ======================================================================== Splash
namespace {
const char* CREATORS[] = {"@Chriz_zirhC", "@Dillerson-d4p", "@FORTUNA2170"};  // game/creators.ts (1.0.6: + @FORTUNA2170)
const int PAGES = 3;
const float HOLD[PAGES] = {4.5f, 7, 6};
}  // namespace
void Splash::run(std::function<void()> d) { done = d; active = true; page = -1; fadeOut = -1; next(); }
void Splash::next() {
  page++; t = 0;
  if (page >= PAGES) { active = false; fadeOut = 0.5f; if (done) done(); }
}
// on to the next screen (ignored for a moment after one appears, so a double press doesn't skip two)
void Splash::skip() { if (active && !locked && t > 0.35f) next(); }
void Splash::tick(float dt) {
  if (fadeOut > 0) fadeOut -= dt;
  if (!active) return;
  t += dt;
  if (locked && page == PAGES - 1) t = std::fmin(t, 0.45f + HOLD[page]);  // still loading: the last screen stays
  if (t > 0.45f + HOLD[page] + 0.45f) next();
}
void Splash::draw(Ui& ui) {
  if (!active && fadeOut <= 0) return;
  float layer = active ? 1 : std::fmax(0.0f, fadeOut / 0.5f);
  ui.rect(0, 0, 960, H, V3(0, 0, 0), layer);
  if (!active) return;
  // each page fades in over 0.45 s, holds, then fades out as the next comes in
  float a = std::fmin(1.0f, t / 0.45f), end = 0.45f + HOLD[page];
  if (t > end) a = std::fmax(0.0f, 1 - (t - end) / 0.45f);
  a *= layer;
  // radial-gradient(ellipse at center, #120a10 0%, #000 70%)
  for (int i = 0; i < 16; i++) {
    float f = 1 - i / 16.0f;
    ui.rect(X0 + W / 2 - W * 0.35f * f, H / 2 - H * 0.35f * f, W * 0.7f * f, H * 0.7f * f, rgb(0x120a10), a * 0.08f);
  }
  float cx = X0 + W / 2;
  const char* hint = "press any button or tap to continue";
  float blink = 0.675f + 0.325f * std::cos(t * 6.2831853f / 1.6f);
  if (page == 0) {
    float y = 128;
    ui.text(FS_BIG, cx, y, "CONTENT WARNING", rgb(0xff6a5a), a, AL_CENTER);
    y += 46 + 9 * U;
    ui.text(FS_MID, cx, y, "This game contains jumpscares, flashing static,", rgb(0xe8e2d0), a, AL_CENTER);
    ui.text(FS_MID, cx, y + 31, "loud sounds and dark themes.", rgb(0xe8e2d0), a, AL_CENTER);
    y += 62 + 14 * U;
    // a little pair of headphones, drawn in pixels (16 x 14)
    struct R { int x, y, w, h; int c; };
    const R px[] = {{5, 1, 6, 1, 0}, {3, 2, 2, 1, 0}, {11, 2, 2, 1, 0}, {2, 3, 1, 2, 0}, {13, 3, 1, 2, 0}, {1, 5, 1, 3, 0}, {14, 5, 1, 3, 0},
                    {1, 8, 4, 6, 1}, {11, 8, 4, 6, 1}, {2, 9, 2, 4, 2}, {12, 9, 2, 4, 2}};
    const int cols[3] = {0xc9a14a, 0xe8e2d0, 0x7a6a5e};
    float ps = 2 * U, px0 = cx - 8 * ps;
    for (const R& r : px) ui.rect(px0 + r.x * ps, y + r.y * ps, r.w * ps, r.h * ps, rgb(cols[r.c]), a);
    y += 14 * ps + 8 * U;
    ui.text(FS_MID, cx, y, "Play with headphones for the best experience.", rgb(0xc9a14a), a, AL_CENTER);
  } else if (page == 1) {
    // (1.0.5) the controls: a PS Vita with a line from each button to what it does (tools/controls/make_controls.py)
    ui.text(FS_BIG, cx, 26, "CONTROLS", rgb(0xf4a6bb), a, AL_CENTER);
    ui.image(controls, 0, 0, 960, H, a);
  } else {
    float y = 70;
    ui.text(FS_BIG, cx, y, "THANK YOU, CREATORS", rgb(0xf4a6bb), a, AL_CENTER);
    y += 46 + 9 * U;
    ui.text(FS_MID, cx, y, "for playing Caf\xc3\xa9 Tin Heart on your channels", rgb(0xe8e2d0), a, AL_CENTER);
    y += 30 + 13 * U;
    // (1.0.6) as many names to a line as fit (three no longer fit on one), smaller if they'd take more than two lines
    std::vector<std::string> lines;
    int fs = FS_BIG;
    for (int pass = 0; pass < 2; pass++) {
      lines.clear();
      for (const char* n : CREATORS) {
        std::string joined = lines.empty() ? std::string(n) : lines.back() + "     " + n;
        if (!lines.empty() && ui.width(fs, joined) <= W - 60) lines.back() = joined;
        else lines.push_back(n);
      }
      if (lines.size() <= 2 || fs == FS_MID) break;
      fs = FS_MID;
    }
    const float lh = fs == FS_BIG ? 46 : 30;
    for (size_t i = 0; i < lines.size(); i++) {
      ui.text(fs, cx, y, lines[i], rgb(0xffe6ec), a, AL_CENTER);
      y += lh + (i + 1 < lines.size() ? 6 : 14 * U);
    }
    const char* how[] = {"Made a video or a stream of the game?", "Post the link in the comments on its itch.io page.",
                         "I watch every one, and everyone I watch gets their name here.", "Any quality, any language with auto-dub or English subtitles."};
    for (const char* l : how) { ui.text(FS_TINY, cx, y, l, rgb(0xa8a08c), a, AL_CENTER); y += 24; }
    ui.text(FS_TINY, cx, y, "\xe2\x80\x94 Karlo", rgb(0xc9a14a), a, AL_CENTER);
  }
  if (!locked) ui.text(FS_TINY, cx, H - 9 * U - 18, hint, rgb(0x5e574a), a * blink, AL_CENTER);
}
