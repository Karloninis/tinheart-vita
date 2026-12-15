#include "ai.h"
#include "mathx.h"
#include <cstring>
#include <map>

const char* ROOM_NAMES[R_COUNT] = {"stage", "dining", "reception", "kitchen", "dressing", "lane", "westHall", "eastHall", "westDoor", "eastDoor", "window", "office"};
const char* AGENT_NAMES[A_COUNT] = {"parfait", "mint", "yuzu", "goma"};
Voice voice;

Room roomByName(const std::string& n) {
  for (int i = 0; i < R_COUNT; i++) if (n == ROOM_NAMES[i]) return (Room)i;
  return R_COUNT;
}

const CamPos CAM_POS[8] = {
    {R_STAGE, {2.1f, 2.7f, -7.5f}}, {R_DINING, {2.15f, 2.5f, -2.75f}}, {R_RECEPTION, {-4.35f, 2.35f, -7.45f}}, {R_KITCHEN, {6.2f, 2.35f, -11.75f}},
    {R_DRESSING, {4.35f, 2.35f, -7.45f}}, {R_LANE, {-2.85f, 2.35f, -11.75f}}, {R_WESTHALL, {-2.85f, 2.4f, -2.45f}}, {R_EASTHALL, {2.85f, 2.4f, -2.45f}},
};

const std::vector<Spot>& spots(Room r) {
  static const float H = 3.14159265f / 2;
  static const std::vector<Spot> S[R_COUNT] = {
      {{0, -10.1f, 0.55f, false, 0}, {-1.3f, -10.0f, 0.55f, false, 0}, {1.3f, -10.0f, 0.55f, false, 0}},
      {{-1.2f, -5.0f, 0, false, 0}, {0.95f, -4.95f, 0, false, 0}, {-0.4f, -3.3f, 0, false, 0}},
      {{-5.7f, -9.5f, 0, false, 0}, {-6.4f, -8.2f, 0, false, 0}},
      {{4.6f, -13.4f, 0, false, 0}, {3.7f, -12.6f, 0, false, 0}},
      {{5.9f, -9.7f, 0, false, 0}, {6.5f, -8.3f, 0, false, 0}},
      {{-5.2f, -13.2f, 0, false, 0}, {-4.2f, -12.3f, 0, false, 0}},
      {{-3.26f, -9.8f, 0, false, 0}, {-3.26f, -6.5f, 0, false, 0}, {-3.26f, -3.6f, 0, false, 0}},
      {{3.26f, -9.8f, 0, false, 0}, {3.26f, -6.5f, 0, false, 0}, {3.26f, -3.6f, 0, false, 0}},
      // (1.0.6) the first one waits at the shutter; anyone else queues behind her in the vestibule, facing the door (the
      // second where the hall light shows her past the first one's shoulder, a third mostly out of sight)
      {{-3.05f, -1.0f, 0, true, H}, {-3.6f, -1.85f, 0, true, 0.998f}, {-3.7f, -0.75f, 0, true, 1.745f}},
      {{3.05f, -1.0f, 0, true, -H}, {3.6f, -1.85f, 0, true, -0.998f}, {3.7f, -0.75f, 0, true, -1.745f}},
      {{-1.25f, -2.78f, 0, true, 0}},
      {{0, 0, 0, false, 0}},
  };
  return S[r];
}

static const std::vector<Room>& graph(Room r) {
  static const std::vector<Room> G[R_COUNT] = {
      {R_DINING}, {R_STAGE, R_WESTHALL, R_EASTHALL, R_WINDOW}, {R_WESTHALL}, {R_EASTHALL}, {R_EASTHALL}, {R_WESTHALL},
      {R_DINING, R_RECEPTION, R_LANE, R_WESTDOOR}, {R_DINING, R_DRESSING, R_KITCHEN, R_EASTDOOR}, {R_WESTHALL}, {R_EASTHALL}, {R_DINING}, {},
  };
  return G[r];
}

int roomDistance(Room a, Room b) {
  bool seen[R_COUNT] = {false};
  std::vector<Room> frontier{a};
  seen[a] = true;
  for (int d = 0; !frontier.empty(); d++) {
    for (Room r : frontier) if (r == b) return d;
    std::vector<Room> next;
    for (Room r : frontier) for (Room n : graph(r)) if (!seen[n]) { seen[n] = true; next.push_back(n); }
    frontier = next;
  }
  return 99;
}
Room stepToward(Room a, Room b) {
  Room best = a;
  int bd = roomDistance(a, b);
  for (Room n : graph(a)) { int d = roomDistance(n, b); if (d < bd) { bd = d; best = n; } }
  return best;
}
std::vector<Room> roomPath(Room a, Room b) {
  std::vector<Room> out{a};
  Room cur = a;
  for (int i = 0; i < 12 && cur != b; i++) { Room n = stepToward(cur, b); if (n == cur) break; out.push_back(n); cur = n; }
  return out;
}

namespace {
struct P2 { float x, z; };
std::vector<P2> portal(Room a, Room b) {
  static std::map<std::pair<int, int>, std::vector<P2>> P = {
      {{R_DINING, R_WESTHALL}, {{-2.0f, -5.2f}, {-3.1f, -5.2f}}},
      {{R_DINING, R_EASTHALL}, {{2.0f, -5.2f}, {3.1f, -5.2f}}},
      {{R_DINING, R_STAGE}, {{0, -6.6f}, {0, -8.5f}, {0, -9.05f}}},
      {{R_DINING, R_WINDOW}, {}},
      {{R_WESTHALL, R_RECEPTION}, {{-3.5f, -8.9f}, {-4.5f, -8.9f}, {-5.3f, -9.35f}}},
      {{R_EASTHALL, R_DRESSING}, {{3.5f, -8.9f}, {4.5f, -8.9f}}},
      {{R_WESTHALL, R_LANE}, {{-3.26f, -10.9f}, {-3.26f, -12.0f}}},
      {{R_EASTHALL, R_KITCHEN}, {{3.26f, -10.9f}, {3.26f, -12.0f}}},
      {{R_WESTHALL, R_WESTDOOR}, {{-3.26f, -2.5f}, {-3.2f, -1.6f}}},
      {{R_EASTHALL, R_EASTDOOR}, {{3.26f, -2.5f}, {3.2f, -1.6f}}},
  };
  auto f = P.find({a, b});
  if (f != P.end()) return f->second;
  auto r = P.find({b, a});
  if (r != P.end()) { std::vector<P2> v(r->second.rbegin(), r->second.rend()); return v; }
  return {};
}
std::vector<P2> diningVia(P2 a, P2 b) {
  auto south = [](P2 p) { return p.z > -4.3f; };
  auto nearWindow = [](P2 p) { return p.x < -0.75f && p.z > -3.05f; };
  std::vector<P2> out;
  if (!(south(a) && south(b))) out.push_back({0, -5.0f});
  if (nearWindow(b) && !nearWindow(a)) out.push_back({-0.5f, -3.0f});
  if (nearWindow(a) && !nearWindow(b)) out.insert(out.begin(), P2{-0.5f, -3.0f});
  return out;
}
}  // namespace

std::vector<WayPt> walkRoute(Room fromRoom, float fx, float fz, Room toRoom, float tx, float tz) {
  auto asRoom = [](Room r) { return r == R_WINDOW ? R_DINING : r; };
  std::vector<Room> rooms = roomPath(asRoom(fromRoom), asRoom(toRoom));
  std::vector<WayPt> out;
  P2 cur{fx, fz};
  for (size_t i = 0; i < rooms.size(); i++) {
    Room room = rooms[i];
    std::vector<P2> next = i + 1 < rooms.size() ? portal(room, rooms[i + 1]) : std::vector<P2>{{tx, tz}};
    P2 leave = next.empty() ? P2{tx, tz} : next[0];
    if (room == R_DINING) for (P2 q : diningVia(cur, leave)) out.push_back({q.x, q.z, room});
    for (size_t j = 0; j < next.size(); j++) {
      bool second = i + 1 < rooms.size() && (int)j >= (int)std::ceil(next.size() / 2.0);
      out.push_back({next[j].x, next[j].z, second ? rooms[i + 1] : room});
    }
    if (!next.empty()) cur = next.back();
  }
  if (!out.empty()) out.back().room = toRoom;
  return out;
}

float floorY(float x, float z) {
  if (std::fabs(x) < 2.35f && z < -9.225f && z > -11.3f) return 0.55f;
  if (std::fabs(x) < 0.7f && z <= -8.875f && z >= -9.225f) return 0.26f;
  return 0;
}
float roomPan(Room r) {
  if (r == R_WINDOW || r == R_DINING || r == R_STAGE) return -0.2f;
  return (r == R_WESTHALL || r == R_RECEPTION || r == R_LANE || r == R_WESTDOOR) ? -0.75f : 0.75f;
}
float spotYaw(Room room, const Spot& s) {
  if (s.hasYaw) return s.yaw;
  for (auto& c : CAM_POS) if (c.room == room) return yawTo(s.x, s.z, c.pos[0], c.pos[2]);
  return 0;
}

// ---------------------------------------------------------------- agents
static bool roomFor(const WorldView& w) { return w.busy < w.cap; }

int Agent::aiNow(int hour) const {
  if (ai <= 0) return 0;
  return std::min(20, ai + (hour >= 2) + (hour >= 3) + (hour >= 4) + voice.boost);
}
int Agent::roll() const { return 1 + (int)(frand() * 20) % 20; }
void Agent::go(const AgentEvents& ev, Room to, int sp, const std::string& v) {
  Room from = room;
  room = to; spot = sp; variant = v;
  if (ev.moved) ev.moved(id, from, to);
}

static bool westish(Room r) { return r == R_WESTHALL || r == R_RECEPTION || r == R_LANE || r == R_WESTDOOR; }
static bool eastish(Room r) { return r == R_EASTHALL || r == R_DRESSING || r == R_KITCHEN || r == R_EASTDOOR; }

std::string Parfait::hearJingle(Room r) {
  if (insideT >= 0 || room == R_OFFICE || ai <= 0) return "";
  if (roomDistance(room, r) > 2) return "";
  Room was = lure;
  lure = r; lureT = 0;
  return room == r ? "Parfait sings along" : was == r ? "" : "Parfait is coming to sing";
}
void Parfait::update(float dt, WorldView& w, const AgentEvents& ev) {
  if (lure != R_COUNT) {
    lureT += dt;
    if (room != lure) {
      if (lureT > 2.2f) {
        lureT = 0;
        Room next = stepToward(room, lure);
        side = westish(next) ? S_LEFT : eastish(next) ? S_RIGHT : side;
        go(ev, next, next == R_STAGE ? 0 : 1, next == lure ? "sing" : "step");
      }
    } else if (variant != "sing") go(ev, room, spot, "sing");
    else if (lureT > 14) { lure = R_COUNT; t = 0; }
    return;
  }
  if (insideT >= 0) {
    insideT += dt;
    if (!w.camsUp || insideT > 4) { if (ev.attack) ev.attack(id); }
    return;
  }
  if ((room == R_WESTDOOR || room == R_EASTDOOR) && w.door(side)) {
    doorT += dt;
    if (doorT > 6) { doorT = 0; t = 0; go(ev, R_DINING, 1); }
    return;
  }
  doorT = 0;
  t += dt;
  if (t < 4.6f) return;
  t = 0;
  if (!w.camsUp) return;
  if (roll() > aiNow(w.hour)) return;
  switch (room) {
    case R_STAGE: go(ev, R_DINING, 0, "step"); break;
    case R_DINING:
      side = frand() < 0.5f ? S_LEFT : S_RIGHT;
      go(ev, side == S_LEFT ? R_WESTHALL : R_EASTHALL, 1, "step");
      break;
    case R_WESTHALL: case R_EASTHALL: if (roomFor(w)) go(ev, side == S_LEFT ? R_WESTDOOR : R_EASTDOOR); break;
    case R_WESTDOOR: case R_EASTDOOR:
      if (w.door(side)) go(ev, R_DINING, 1);
      else { insideT = 0; go(ev, R_OFFICE); }
      break;
    default: {
      Room next = stepToward(room, R_DINING);
      side = (next == R_WESTHALL || next == R_WESTDOOR) ? S_LEFT : (next == R_EASTHALL || next == R_EASTDOOR) ? S_RIGHT : side;
      go(ev, next, 1, "step");
    }
  }
}

std::string Mint::hearJingle(Room r) {
  if (room != R_RECEPTION || ai <= 0) return "";
  patience = std::min(0.99f, patience + (r == R_RECEPTION ? 0.35f : 0.15f));
  return r == R_RECEPTION ? "Mint is NOT happy about that" : "Mint didn't like that";
}
void Mint::update(float dt, WorldView& w, const AgentEvents& ev) {
  int a = aiNow(w.hour);
  if (room == R_RECEPTION) {
    if (a == 0) return;
    if (w.camRoom == R_RECEPTION) patience = std::max(0.0f, patience - dt * 0.5f);
    else patience += dt * (0.25f + a * 0.1f) / 20;
    int sp = patience < 0.75f ? 0 : 1;
    std::string v = patience < 0.4f ? "" : patience < 0.75f ? "turn" : "step";
    if (sp != spot || v != variant) go(ev, R_RECEPTION, sp, v);
    if (patience >= 1) {
      t = 0;
      if (windowOn && frand() < 0.5f) go(ev, R_DINING, 2, "step");
      else go(ev, R_WESTHALL, 2, "step");
    }
  } else if (room == R_DINING) {
    t += dt;
    if (t > 4.5f - a * 0.1f && roomFor(w)) { t = 0; knockT = 0; go(ev, R_WINDOW); }
  } else if (room == R_WINDOW) {
    t += dt; knockT -= dt;
    if (knockT <= 0) { knockT = 1.4f; if (ev.knock) ev.knock(id); }
    if (t > std::max(4.0f, 7 - a * 0.12f)) {
      t = 0;
      if (w.blinds()) { patience = 0; go(ev, R_RECEPTION); }
      else if (ev.attack) ev.attack(id);
    }
  } else if (room == R_WESTHALL) {
    t += dt;
    if (t > 5 - a * 0.12f && roomFor(w)) { t = 0; bangs = 0; go(ev, R_WESTDOOR); }
  } else if (room == R_WESTDOOR) {
    t += dt;
    if (t > (bangs ? 2.6f : 3.2f)) {
      t = 0;
      if (!w.door(S_LEFT)) { if (ev.attack) ev.attack(id); return; }
      if (ev.bang) ev.bang(id, S_LEFT);
      if (++bangs >= 3) { bangs = 0; patience = 0; go(ev, R_RECEPTION); }
    }
  }
}

std::string Yuzu::hearJingle(Room r, const AgentEvents& ev) {
  if (sprint >= 0 || ai <= 0) return "";
  if (r == R_KITCHEN && room == R_LANE) { stage = 0; awayT = 14 + frand() * 8; go(ev, R_KITCHEN, 1); return "Yuzu skates off to fetch the order"; }
  if (r == R_LANE && room == R_LANE) { stage = std::min(2, stage + 1); go(ev, R_LANE, 1, stage == 2 ? "ready" : ""); return "Yuzu gets fired up!"; }
  return "";
}
void Yuzu::update(float dt, WorldView& w, const AgentEvents& ev) {
  if (room == R_KITCHEN) {
    awayT -= dt;
    if (awayT <= 0) { t = 0; go(ev, R_LANE); }
    return;
  }
  if (sprint >= 0) {
    sprint += dt;
    float k = std::min(1.0f, sprint / RUN);
    hasPos = true; px = -3.26f; pz = -10.6f + (-2.5f + 10.6f) * (k * (0.6f + 0.4f * k)); pyaw = 0;
    if (k >= 1) {
      hasPos = false; sprint = -1;
      if (w.door(S_LEFT)) { if (ev.bang) ev.bang(id, S_LEFT); stage = 0; t = -12; go(ev, R_LANE); }
      else if (ev.attack) ev.attack(id);
    }
    return;
  }
  t += dt;
  if (t < 6.2f) return;
  t = 0;
  if (roll() > aiNow(w.hour)) return;
  if (stage >= 2 && !roomFor(w)) return;
  stage++;
  if (stage >= 3) { sprint = 0; go(ev, R_WESTHALL, 0, "run"); }
  else go(ev, R_LANE, stage >= 1 ? 1 : 0, stage == 2 ? "ready" : "");
}

std::string Goma::hearJingle(Room r, const AgentEvents& ev) {
  if (room == R_DRESSING || room == R_OFFICE) return "";
  if (r != room && !(r == R_EASTHALL && room == R_EASTDOOR)) return "";
  lurk = 0; flash = 0; t = 0; go(ev, R_DRESSING, 0, "flee");
  return "Goma runs back to her room";
}
void Goma::update(float dt, WorldView& w, const AgentEvents& ev) {
  int a = aiNow(w.hour);
  if (room == R_EASTDOOR) {
    bool closed = w.door(S_RIGHT);
    if (doorWas && !closed) lurk = std::max(0.0f, limit(a) - 2.5f);
    doorWas = closed;
    if (closed) {
      scratchT -= dt;
      if (scratchT <= 0) { scratchT = 3.5f + frand() * 2.5f; if (ev.scratch) ev.scratch(id); }
      return;
    }
    if (w.light(S_RIGHT)) {
      flash += dt;
      if (flash > 0.45f) { flash = 0; lurk = 0; t = 0; go(ev, frand() < 0.5f ? R_DRESSING : R_EASTHALL, 0, "flee"); }
      return;
    }
    lurk += dt;
    if (lurk > limit(a)) { lurk = 0; if (ev.attack) ev.attack(id); }
    return;
  }
  t += dt;
  if (t < 5.5f) return;
  t = 0;
  if (w.light(S_RIGHT)) return;
  if (roll() > a) return;
  if (room == R_DRESSING) go(ev, R_EASTHALL, 0);
  else if (room == R_EASTHALL && spot == 0) go(ev, R_EASTHALL, 2, "step");
  else if (room == R_EASTHALL && roomFor(w)) { lurk = 0; flash = 0; scratchT = 1.5f; doorWas = w.door(S_RIGHT); go(ev, R_EASTDOOR); }
}

// ---------------------------------------------------------------- nights + director
const int NIGHT_AI[7][A_COUNT] = {
    {0, 0, 0, 0}, {0, 3, 0, 4}, {0, 5, 4, 5}, {5, 6, 6, 6}, {8, 8, 8, 9}, {11, 11, 10, 12}, {15, 16, 14, 17},
};
NightFeatures nightFeatures(int n) {
  NightFeatures f;
  f.window = n >= 3; f.faults = n >= 4; f.cap = n <= 2 ? 1 : n <= 4 ? 2 : n == 5 ? 3 : 4;
  return f;
}
int Director::busy() {
  int b = 0;
  for (int i = 0; i < A_COUNT; i++) {
    Room r = agent((AgentId)i).room;
    if (r == R_WESTDOOR || r == R_EASTDOOR || r == R_WINDOW || r == R_OFFICE) b++;
  }
  return b + (yuzu.sprint >= 0 ? 1 : 0);
}
void Director::update(float dt, WorldView& w, const AgentEvents& ev) {
  w.cap = cap;
  for (int i = 0; i < A_COUNT; i++) {
    w.busy = busy();
    Agent& a = agent((AgentId)i);
    if (a.arriveT > 0) { a.arriveT -= dt; continue; }
    a.update(dt, w, ev);
  }
}
std::vector<std::string> Director::jingle(Room room, const AgentEvents& ev) {
  std::vector<std::string> out;
  for (const std::string& s : {yuzu.hearJingle(room, ev), parfait.hearJingle(room), goma.hearJingle(room, ev), mint.hearJingle(room)})
    if (!s.empty()) out.push_back(s);
  return out;
}
