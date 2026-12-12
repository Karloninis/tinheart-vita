// The cast's AI (ai/agents.ts) and the café's room graph (office/cafe.ts: ROOM_GRAPH, SPOTS, walkRoute...), ported.
// Each one walks the room graph toward the office with her own rule (see agents.ts's header for the design).
#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

enum Room { R_STAGE, R_DINING, R_RECEPTION, R_KITCHEN, R_DRESSING, R_LANE, R_WESTHALL, R_EASTHALL, R_WESTDOOR, R_EASTDOOR, R_WINDOW, R_OFFICE, R_COUNT };
enum AgentId { A_PARFAIT, A_MINT, A_YUZU, A_GOMA, A_COUNT };
enum Side { S_LEFT = 0, S_RIGHT = 1 };
extern const char* ROOM_NAMES[R_COUNT];
extern const char* AGENT_NAMES[A_COUNT];
Room roomByName(const std::string& n);

struct Spot { float x, z, y; bool hasYaw; float yaw; };
const std::vector<Spot>& spots(Room r);
int roomDistance(Room a, Room b);
Room stepToward(Room a, Room b);
std::vector<Room> roomPath(Room a, Room b);
struct WayPt { float x, z; Room room; };
std::vector<WayPt> walkRoute(Room fromRoom, float fx, float fz, Room toRoom, float tx, float tz);
float floorY(float x, float z);
float roomPan(Room r);
inline float yawTo(float x, float z, float tx, float tz) { return std::atan2(tx - x, tz - z); }
float spotYaw(Room room, const Spot& s);
struct CamPos { Room room; float pos[3]; };
extern const CamPos CAM_POS[8];  // for yaw-to-camera and the lens (same numbers as scene.cams)

struct WorldView {
  bool camsUp = false;
  Room camRoom = R_COUNT;  // R_COUNT = tablet down
  std::function<bool(Side)> door, light;
  std::function<bool()> blinds;
  int hour = 0;
  int busy = 0, cap = 4;
};
struct AgentEvents {
  std::function<void(AgentId, Room, Room)> moved;
  std::function<void(AgentId, Side)> bang;
  std::function<void(AgentId)> attack, knock, scratch;
};
struct Voice { int boost = 0; };
extern Voice voice;
constexpr int VOICE_BOOST = 2;

struct Agent {
  AgentId id;
  Room room = R_STAGE;
  int spot = 0;
  std::string variant;
  bool hasPos = false;
  float px = 0, pz = 0, pyaw = 0;
  float t = 0, arriveT = 0;
  int ai = 0;
  Agent(AgentId i, int a) : id(i), ai(a) {}
  virtual ~Agent() {}
  void hold(float sec) { arriveT = std::max(arriveT, std::min(2.5f, sec)); }
  int aiNow(int hour) const;
  int roll() const;
  void go(const AgentEvents& ev, Room to, int spot = 0, const std::string& variant = "");
  std::string placeKey() const { return std::string(ROOM_NAMES[room]) + "|" + std::to_string(spot) + "|" + variant; }
  virtual void update(float dt, WorldView& w, const AgentEvents& ev) = 0;
};

struct Parfait : Agent {
  Side side = S_LEFT;
  float insideT = -1, lureT = 0, doorT = 0;
  Room lure = R_COUNT;
  Parfait(int ai) : Agent(A_PARFAIT, ai) {}
  std::string hearJingle(Room room);
  void update(float dt, WorldView& w, const AgentEvents& ev) override;
};
struct Mint : Agent {
  float patience = 0, knockT = 0;
  int bangs = 0;
  bool windowOn;
  Mint(int ai, bool window) : Agent(A_MINT, ai), windowOn(window) { room = R_RECEPTION; }
  std::string hearJingle(Room room);
  void update(float dt, WorldView& w, const AgentEvents& ev) override;
};
struct Yuzu : Agent {
  int stage = 0;
  float sprint = -1, awayT = 0;
  static constexpr float RUN = 3.4f;
  Yuzu(int ai) : Agent(A_YUZU, ai) { room = R_LANE; }
  std::string hearJingle(Room room, const AgentEvents& ev);
  void update(float dt, WorldView& w, const AgentEvents& ev) override;
};
struct Goma : Agent {
  float lurk = 0, flash = 0, scratchT = 0;
  bool doorWas = false;
  Goma(int ai) : Agent(A_GOMA, ai) { room = R_DRESSING; }
  float limit(int ai) const { return std::max(4.0f, 13 - ai * 0.45f); }
  std::string hearJingle(Room room, const AgentEvents& ev);
  void update(float dt, WorldView& w, const AgentEvents& ev) override;
};

struct NightFeatures { bool window = false, faults = false; int cap = 4; };
NightFeatures nightFeatures(int n);
extern const int NIGHT_AI[7][A_COUNT];  // [night 1..6] (index 0 unused)

struct Director {
  Parfait parfait;
  Mint mint;
  Yuzu yuzu;
  Goma goma;
  int cap;
  Director(const int levels[A_COUNT], NightFeatures f)
      : parfait(levels[A_PARFAIT]), mint(levels[A_MINT], f.window), yuzu(levels[A_YUZU]), goma(levels[A_GOMA]), cap(f.cap) {}
  Agent& agent(AgentId id) { return id == A_PARFAIT ? (Agent&)parfait : id == A_MINT ? (Agent&)mint : id == A_YUZU ? (Agent&)yuzu : (Agent&)goma; }
  int busy();
  void update(float dt, WorldView& w, const AgentEvents& ev);
  std::vector<std::string> jingle(Room room, const AgentEvents& ev);
};
