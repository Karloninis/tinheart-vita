#include "lore.h"
#include "hud.h"
#include "platform.h"
#include "stb_image.h"
#include <cmath>
#include <map>
#include <cstdio>
#include <sstream>

void Lore::bind(Scene& s) {
  // tools/export/lore.py: index|night|secret|room|kind|title
  std::vector<uint8_t> d = plat::readFile("assets/lore.txt");
  std::stringstream in(std::string(d.begin(), d.end()));
  std::string line;
  while (std::getline(in, line)) {
    if (line.rfind("MAIN ", 0) == 0) { mainPapers = atoi(line.c_str() + 5); continue; }
    if (line.rfind("SECRET ", 0) == 0) { secret = atoi(line.c_str() + 7); continue; }
    std::stringstream ls(line);
    std::string f[6];
    for (int i = 0; i < 6 && std::getline(ls, f[i], i < 5 ? '|' : '\n'); i++) {}
    if (f[0].empty()) continue;
    Clipping c;
    c.night = atoi(f[1].c_str()); c.secret = f[2] == "1"; c.room = f[3] == "office" ? R_OFFICE : roomByName(f[3]); c.kind = f[4]; c.title = f[5];
    clips.push_back(c);
  }
  for (size_t i = 0; i < clips.size(); i++) {
    char n[16];
    snprintf(n, sizeof n, "clip_%d", (int)i);
    Entity* e = s.entity(n);
    clip.push_back(e);
    V3 lo, hi;
    bounds(s, e, lo, hi);
    bmin.push_back(lo); bmax.push_back(hi);
  }
  heart = s.entity("fifth_heart");
  V3 lo, hi;
  bounds(s, heart, lo, hi);
  bmin.push_back(lo); bmax.push_back(hi);
  mirror = s.entity("lore_mirror"); stay = s.entity("lore_stay"); flyer = s.entity("lore_flyer");
  for (int i = 0;; i++) {
    char n[16];
    snprintf(n, sizeof n, "hat_%d", i);
    Entity* e = s.entity(n);
    if (!e) break;
    hat.push_back(e);
  }
  setNight(0, {}, false);
  plat::log("lore: %d papers (%d main, secret %d), %d hat parts", (int)clips.size(), mainPapers, secret, (int)hat.size());
}

void Lore::bounds(const Scene& s, Entity* e, V3& lo, V3& hi) {
  lo = V3(1e9f, 1e9f, 1e9f); hi = V3(-1e9f, -1e9f, -1e9f);
  if (!e) { lo = hi = V3(); return; }
  for (const Draw& d : e->draws) {
    const Mesh& m = s.meshes[d.mesh];
    lo = V3(std::fmin(lo.x, m.bmin.x), std::fmin(lo.y, m.bmin.y), std::fmin(lo.z, m.bmin.z));
    hi = V3(std::fmax(hi.x, m.bmax.x), std::fmax(hi.y, m.bmax.y), std::fmax(hi.z, m.bmax.z));
  }
  if (e->kind == ENT_MOVING) {  // the heart's mesh is in its own frame: move its bounds to where it stands
    M4 w = e->parentWorld * M4::trs(e->pos, e->quat, e->scale);
    V3 c = w.point((lo + hi) * 0.5f), h = (hi - lo) * 0.5f;
    float r = std::fmax(h.x, std::fmax(h.y, h.z));
    lo = c - V3(r, r, r); hi = c + V3(r, r, r);
  }
}

void Lore::walterHat(bool on) { for (Entity* e : hat) e->visible = on; }

void Lore::setNight(int n, const std::vector<int>& out, bool h) {
  for (size_t i = 0; i < clip.size(); i++) if (clip[i]) clip[i]->visible = has(out, (int)i);
  if (heart) heart->visible = h;
  if (flyer) flyer->visible = n >= 3;
  if (mirror) mirror->visible = n >= 5;
  if (stay) stay->visible = n >= 6;
}
void Lore::showHeart(bool on) { if (heart) heart->visible = on; }

// the heart turns slowly so it catches the light on the camera
void Lore::update(float dt) {
  if (!heart || !heart->visible) return;
  spin += dt;
  heart->quat = quatEuler(0, 0.75f + std::sin(spin * 0.8f) * 0.5f, 0, "XYZ");
}

void Lore::take(int i) {
  if (i == HEART) { if (heart) heart->visible = false; }
  else if (i >= 0 && i < (int)clip.size() && clip[i]) clip[i]->visible = false;
}

std::vector<int> Lore::pickables(Room room) const {
  std::vector<int> out;
  for (size_t i = 0; i < clip.size(); i++) if (clip[i] && clip[i]->visible && clips[i].room == room) out.push_back((int)i);
  if (heart && heart->visible && room == R_DINING) out.push_back(HEART);
  return out;
}

int Lore::mainFound(const std::vector<int>& found) const {
  int n = 0;
  for (int i : found) if (i >= 0 && i < (int)clips.size() && !clips[i].secret) n++;
  return n;
}

// which papers can be lying around on a night (7 = the custom night): tonight's and every earlier one not found yet,
// and now and then (from Night 3) the secret one: always on Night 6 once you've found the other twelve
std::vector<int> Lore::cluesFor(int n, const std::vector<int>& found, float roll) const {
  std::vector<int> out;
  for (size_t i = 0; i < clips.size(); i++)
    if (!clips[i].secret && clips[i].night <= std::min(n, 6) && !has(found, (int)i)) out.push_back((int)i);
  if (n >= 3 && !has(found, secret) && (roll < 0.3f || (n == 6 && mainFound(found) >= mainPapers))) out.push_back(secret);
  return out;
}

int Lore::pick(const CameraView& cam, Room room, float tapX, float tapY, float warp) const {
  std::vector<int> list = pickables(room);
  if (list.empty()) return -1;
  M4 vp = M4::perspective(cam.fov, (float)Renderer::OUT_W / Renderer::OUT_H, cam.nearZ, cam.farZ) * cam.world.rigidInverse();
  auto project = [&](const V3& p, float& x, float& y) {
    float cx = vp.m[0] * p.x + vp.m[4] * p.y + vp.m[8] * p.z + vp.m[12];
    float cy = vp.m[1] * p.x + vp.m[5] * p.y + vp.m[9] * p.z + vp.m[13];
    float cw = vp.m[3] * p.x + vp.m[7] * p.y + vp.m[11] * p.z + vp.m[15];
    if (cw <= 0.01f) return false;
    x = cx / cw; y = cy / cw;
    return true;
  };
  float tx = 0, ty = 0;
  if (tapX >= 0) {
    // the tap in the picture's NDC, then where the warped feed actually shows it (pickClip)
    float nx = (tapX - Ui::X0) / Ui::W * 2 - 1, ny = 1 - tapY / Ui::H * 2;
    float u = nx / 2, v = ny / 2, k = 1 + warp * 0.12f * (u * u + v * v) * 4;
    tx = u * k * 2; ty = v * k * 2;
  }
  int best = -1;
  float bestD = 1e9f;
  for (int id : list) {
    int bi = id == HEART ? (int)bmin.size() - 1 : id;
    const V3 &lo = bmin[bi], &hi = bmax[bi];
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    bool front = true;
    for (int c = 0; c < 8; c++) {
      V3 p((c & 1) ? hi.x : lo.x, (c & 2) ? hi.y : lo.y, (c & 4) ? hi.z : lo.z);
      float x, y;
      if (!project(p, x, y)) { front = false; break; }
      x0 = std::fmin(x0, x); y0 = std::fmin(y0, y); x1 = std::fmax(x1, x); y1 = std::fmax(y1, y);
    }
    if (!front) continue;
    float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    if (tapX >= 0) {
      // a finger is wider than a paper far away: at least ~24 px of slack
      float padX = 24.0f / Ui::W * 2, padY = 24.0f / Ui::H * 2;
      if (tx < x0 - padX || tx > x1 + padX || ty < y0 - padY || ty > y1 + padY) continue;
    } else if (std::fabs(cx) > 0.92f || std::fabs(cy) > 0.92f) continue;  // the d-pad takes one that's in the picture
    float d = (tapX >= 0) ? std::hypot(tx - cx, ty - cy) : std::hypot(cx, cy);
    if (d < bestD) { bestD = d; best = id; }
  }
  return best;
}

// ======================================================================== the cards
namespace {
struct CachedCard { GLuint tex = 0; int w = 0, h = 0; };
std::map<int, CachedCard> cardCache;
}  // namespace
void CardImage::preload(int i) {
  if (cardCache.count(i)) return;
  char path[48];
  if (i == HEART) snprintf(path, sizeof path, "assets/cards/heart.png");
  else snprintf(path, sizeof path, "assets/cards/clip_%d.png", i);
  std::vector<uint8_t> png = plat::readFile(path);
  int w = 0, h = 0, n = 0;
  unsigned char* px = png.empty() ? nullptr : stbi_load_from_memory(png.data(), (int)png.size(), &w, &h, &n, 4);
  if (!px) { plat::log("no card %s", path); return; }
  CachedCard c;
  c.w = w; c.h = h;
  glGenTextures(1, &c.tex);
  glBindTexture(GL_TEXTURE_2D, c.tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  stbi_image_free(px);
  cardCache[i] = c;
}
void CardImage::load(int i) {
  if (i == shown && tex) return;
  free();
  preload(i);  // (already done at start-up: this finds it)
  auto it = cardCache.find(i);
  if (it == cardCache.end()) return;
  tex = it->second.tex; w = it->second.w; h = it->second.h;
  shown = i;
}
void CardImage::free() { tex = 0; shown = -1; }

void ClipCard::show(int i, int found, int total, float sec, bool secretPaper) {
  img.load(i);
  char h[48];
  if (i == HEART) snprintf(h, sizeof h, "THE FIFTH HEART");
  else if (secretPaper) snprintf(h, sizeof h, "\xe2\x98\x85 A SECRET PAPER \xe2\x98\x85");
  else snprintf(h, sizeof h, "FOUND %d / %d", found, total);
  head = h;
  foot = i == HEART ? "\xe2\x96\xbc or tap to close \xc2\xb7 hold on to it until 6 AM" : "\xe2\x96\xbc or tap to close \xc2\xb7 Extras > Archive keeps it";
  t = sec;
}

void ClipCard::hide() { t = 0; img.free(); }

void ClipCard::draw(Ui& ui) {
  if (!open()) return;
  const float U = Ui::U;
  bx = Ui::X0 + 8 * U; by = 64 * U;
  float y = by;
  ui.text(FS_SMALL, bx, y, head, rgb(0xf4a6bb));
  y += 24 + 2 * U;
  // the card at its own size, shrunk only if it would run off the bottom of the screen
  float w = (float)img.w, hh = (float)img.h, room = Ui::H - y - 2 * U - 20 - 6;
  if (hh > room && hh > 0) { w *= room / hh; hh = room; }
  ui.image(img.tex, bx, y, w, hh);
  y += hh + 2 * U;
  ui.text(FS_TINY, bx, y, foot, rgb(0xc8c0aa));
  bw = std::fmax(w, 162 * U); bh = y + 20 - by;
}
