#include "mover.h"
#include "mathx.h"
#include <cmath>

namespace {
const float PI = 3.14159265f;
struct Gait { Motion m; float speed; };
const Gait GAIT[A_COUNT] = {{M_IDOL, 0.9f}, {M_STIFF, 0.85f}, {M_SKATE, 2.0f}, {M_CREEP, 0.65f}};
const float GOMA_FIDGET[4][2] = {{5.9f, -9.7f}, {6.35f, -8.45f}, {5.3f, -8.15f}, {5.6f, -9.95f}};
const float STAGE_SPOTS[3][2] = {{0, -10.1f}, {-1.3f, -10.0f}, {1.3f, -10.0f}};

bool isEdge(Room r) { return r == R_WESTDOOR || r == R_EASTDOOR || r == R_WINDOW; }
float wrapA(float a) { return std::atan2(std::sin(a), std::cos(a)); }
float sgn(float v) { return v < 0 ? -1.0f : v > 0 ? 1.0f : 0.0f; }
const CamPos* lens(Room r) {
  for (auto& c : CAM_POS) if (c.room == r) return &c;
  return nullptr;
}
void setVar(Character& ch, const std::string& v) { if (ch.variant != v) ch.setVariant(v); }

// round the route's corners into short arcs, so she curves round them instead of pivoting
template <class P>
std::vector<P> rounded(float sx, float sz, const std::vector<WayPt>& route) {
  std::vector<P> pts;
  pts.push_back({sx, sz, route.empty() ? R_DINING : route[0].room});
  for (auto& w : route) pts.push_back({w.x, w.z, w.room});
  std::vector<P> out;
  for (size_t i = 1; i < pts.size(); i++) {
    const P &a = pts[i - 1], &b = pts[i];
    if (i + 1 >= pts.size()) { out.push_back(b); break; }
    const P& c = pts[i + 1];
    float ab = std::hypot(b.x - a.x, b.z - a.z), bc = std::hypot(c.x - b.x, c.z - b.z);
    float r = std::min(0.6f, std::min(ab * 0.45f, bc * 0.45f));
    if (r < 0.06f) { out.push_back(b); continue; }
    float p0x = b.x - ((b.x - a.x) / ab) * r, p0z = b.z - ((b.z - a.z) / ab) * r;
    float p2x = b.x + ((c.x - b.x) / bc) * r, p2z = b.z + ((c.z - b.z) / bc) * r;
    for (int k = 0; k <= 4; k++) {
      float t = k / 4.0f, u = 1 - t;
      out.push_back({u * u * p0x + 2 * u * t * b.x + t * t * p2x, u * u * p0z + 2 * u * t * b.z + t * t * p2z, b.room});
    }
  }
  return out;
}
}  // namespace

void Mover::sprint(AgentId id, Character& ch, float x, float z, float yaw) {
  setVar(ch, ""); ch.motion = M_SKATE; ch.moveSpeed = 4.4f;
  ch.setFoot(x, z, yaw, 0);
  St& s = st[id];
  if (s.on) { s.x = x; s.z = z; s.yaw = yaw; s.room = R_WESTHALL; s.path.clear(); }
  else {
    s = St();
    s.on = true; s.x = x; s.z = z; s.yaw = yaw; s.room = R_WESTHALL; s.gait = M_SKATE;
    s.home = MoveTarget{R_WESTHALL, x, z, yaw, 0, "", 0};
  }
}

float Mover::goTo(AgentId id, Character& ch, const MoveTarget& t) {
  St& s = st[id];
  if (!s.on) {
    setVar(ch, t.variant); ch.place(t.x, t.z, t.yaw, t.y); ch.motion = idle(id, t); ch.moveSpeed = 0;
    s = St();
    s.on = true; s.x = t.x; s.z = t.z; s.yaw = t.yaw; s.room = t.room; s.gait = M_WALK; s.home = t; s.idleT = 2 + frand() * 4;
    return 0;
  }
  s.home = t; s.turning = false;
  std::vector<WayPt> route = walkRoute(s.room, s.x, s.z, t.room, t.x, t.z);
  float len = 0, px = s.x, pz = s.z;
  for (auto& w : route) { len += std::hypot(w.x - px, w.z - pz); px = w.x; pz = w.z; }
  if (len < 0.05f) { arrive(id, ch, s); return 0; }
  if (len > 30) { s.on = false; return goTo(id, ch, t); }  // something odd: just place her
  Motion gait = t.variant == "flee" ? M_RUN : GAIT[id].m;
  float base = t.variant == "flee" ? 2.6f : GAIT[id].speed;
  float time = std::min(len / base, std::max(3.0f, len / 2.6f));
  if (isEdge(t.room)) time = std::min(time, 1.2f);  // the last rush to a door or the window
  s.path = rounded<P>(s.x, s.z, route); s.gait = gait; s.speed = len / time;
  setVar(ch, ""); ch.motion = gait; ch.moveSpeed = s.speed;
  return time;
}

void Mover::update(AgentId id, Character& ch, float dt, Room watched) {
  St& s = st[id];
  if (!s.on) return;
  if (!s.path.empty()) { walk(id, ch, s, dt); return; }
  // standing: turn toward where she should face, then idle
  const MoveTarget& home = s.home;
  float dHome = std::hypot(s.x - home.x, s.z - home.z);
  if (s.turning) {
    // turning on the spot: a few small steps round, not a spin
    float d = wrapA(s.turnTo - s.yaw), step = dt * 2.2f;
    s.yaw += std::fabs(d) < step ? d : sgn(d) * step;
    if (std::fabs(d) < step) s.turning = false;
    ch.setFoot(s.x, s.z, s.yaw, dHome < 0.4f ? home.y : floorY(s.x, s.z));
    if (s.turning && std::fabs(d) > 0.25f) { setVar(ch, ""); ch.motion = GAIT[id].m; ch.moveSpeed = 0.35f; return; }
    if (!s.turning && dHome < 0.4f) setVar(ch, home.variant);
  }
  bool goma = id == A_GOMA && home.room == R_EASTDOOR && lit;
  ch.motion = goma ? M_FLINCH : idle(id, home);
  ch.moveSpeed = 0;
  if (s.turning) return;
  s.idleT -= dt;
  if (s.idleT > 0) return;
  // pottering about
  bool solo = !crowded[home.room];
  if (id == A_PARFAIT && home.room == R_STAGE && home.variant.empty() && solo) {
    s.patrolI = (s.patrolI + 1 + (int)(frand() * 2) % 2) % 3;
    stroll(ch, s, STAGE_SPOTS[s.patrolI][0], STAGE_SPOTS[s.patrolI][1], M_IDOL, 0.7f);
    s.idleT = 5 + frand() * 5;
  } else if (id == A_GOMA && home.room == R_DRESSING && home.variant.empty() && solo) {
    s.patrolI = (s.patrolI + 1 + (int)(frand() * 3) % 3) % 4;
    stroll(ch, s, GOMA_FIDGET[s.patrolI][0], GOMA_FIDGET[s.patrolI][1], M_CREEP, 0.5f);
    s.idleT = 7 + frand() * 8;
  } else if (!isEdge(home.room) && id != A_YUZU && watched != home.room && frand() < 0.5f) {
    // between checks: a step toward the camera, or back to her spot
    if (const CamPos* L = lens(home.room)) {
      bool back = dHome > 0.1f;
      float dx = L->pos[0] - home.x, dz = L->pos[2] - home.z, n = std::hypot(dx, dz);
      if (n == 0) n = 1;
      float k = back ? 0 : 0.15f + frand() * 0.2f;
      stroll(ch, s, home.x + (dx / n) * k, home.z + (dz / n) * k, GAIT[id].m, 0.5f);
    }
    s.idleT = 3 + frand() * 5;
  } else s.idleT = 2 + frand() * 3;
}

void Mover::stroll(Character& ch, St& s, float tx, float tz, Motion gait, float speed) {
  if (std::hypot(tx - s.x, tz - s.z) < 0.05f) return;
  s.path.assign(1, P{tx, tz, s.room}); s.gait = gait; s.speed = speed;
  setVar(ch, ""); ch.motion = gait; ch.moveSpeed = speed;
}

// a point about `dist` metres further along her path (where she steers toward)
void Mover::ahead(const St& s, float dist, float& ax, float& az) const {
  float px = s.x, pz = s.z, left = dist;
  for (auto& w : s.path) {
    float dx = w.x - px, dz = w.z - pz, d = std::hypot(dx, dz);
    if (d >= left) { float m = std::max(d, 1e-6f); ax = px + (dx / m) * left; az = pz + (dz / m) * left; return; }
    left -= d; px = w.x; pz = w.z;
  }
  ax = px; az = pz;
}

void Mover::walk(AgentId id, Character& ch, St& s, float dt) {
  // steer toward a point a little ahead at a limited turn rate, and slow down while she's still facing away from her
  // way (so a sharp turn happens mostly on the spot instead of sliding sideways)
  float ax, az;
  ahead(s, 0.5f, ax, az);
  if (std::hypot(ax - s.x, az - s.z) > 0.02f) {
    float dd = wrapA(yawTo(s.x, s.z, ax, az) - s.yaw), turn = dt * (s.gait == M_RUN || s.gait == M_SKATE ? 5 : 3.2f);
    s.yaw += std::fabs(dd) < turn ? dd : sgn(dd) * turn;
  }
  float off = std::fabs(wrapA(yawTo(s.x, s.z, ax, az) - s.yaw));
  float k = std::max(0.15f, std::cos(std::min(off, PI / 2)));
  float left = s.speed * k * dt;
  while (left > 0 && !s.path.empty()) {
    const P w = s.path.front();
    float dx = w.x - s.x, dz = w.z - s.z, d = std::hypot(dx, dz);
    if (d <= left) { s.x = w.x; s.z = w.z; s.room = w.room; s.path.erase(s.path.begin()); left -= d; }
    else { s.x += (dx / d) * left; s.z += (dz / d) * left; left = 0; }
  }
  ch.motion = s.gait; ch.moveSpeed = s.speed * k;
  ch.setFoot(s.x, s.z, s.yaw, floorY(s.x, s.z));
  if (s.path.empty()) arrive(id, ch, s);
}

// at the end of a walk: take up her spot's pose and turn the way the spot faces
void Mover::arrive(AgentId id, Character& ch, St& s) {
  const MoveTarget& h = s.home;
  bool atHome = std::hypot(s.x - h.x, s.z - h.z) < 0.4f;
  if (atHome) setVar(ch, h.variant);
  ch.motion = idle(id, h); ch.moveSpeed = 0;
  // at her own spot she faces the spot's way; elsewhere (pottering) she faces the room's camera now and then
  const CamPos* L = lens(h.room);
  if (atHome) { s.turning = true; s.turnTo = h.yaw; }
  else if (L && frand() < 0.6f) { s.turning = true; s.turnTo = yawTo(s.x, s.z, L->pos[0], L->pos[2]); }
  else s.turning = false;
  ch.setFoot(s.x, s.z, s.yaw, atHome ? h.y : floorY(s.x, s.z));
}

// how she idles where she stands
Motion Mover::idle(AgentId id, const MoveTarget& t) const {
  if (t.room == R_WESTDOOR || t.room == R_EASTDOOR) return id == A_PARFAIT ? M_SWAY : id == A_MINT ? M_TAP : id == A_GOMA ? M_PEEK : M_BREATHE;
  if (t.room == R_WINDOW) return M_KNOCK;
  if (t.variant == "sing") return M_SWAY;
  if (id == A_YUZU) return t.variant == "ready" ? M_READY : t.spot >= 1 ? M_ROCK : M_BREATHE;
  if (id == A_MINT && (t.variant == "turn" || t.variant == "step")) return M_TAP;
  return M_BREATHE;
}

bool Mover::where(AgentId id, float& x, float& z, Room& room, bool& walking) const {
  const St& s = st[id];
  if (!s.on) return false;
  x = s.x; z = s.z; room = s.room; walking = !s.path.empty();
  return true;
}
