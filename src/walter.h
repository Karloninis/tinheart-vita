// The rare secret (game/walter.ts + characters/ghost.ts): Walter Pryce, table four's regular, still waiting for the
// closing song to finish so he can go home. Some nights (from Night 2, about one in ten) he sits down at table four
// after 2 AM. Catch him on CAM 2 and he's gone from the table the moment you look away; put the tablet down and he's
// standing across your desk, head bowed under his hat. Pull the tablet back up, or look away, and he's gone. Stare,
// and he lifts his head: the night cuts out.
// The model is the browser game's restyled Base_Male, exported with the cast (assets/cast.tcc, "walter"): his
// poses are its variants, and its extras name his head, cane parts and eye / glow materials. He's drawn through a
// stipple (cast_render.cpp): part of him just isn't there.
#pragma once
#include "cast.h"

enum WalterStage { WS_OFF, WS_WAITING, WS_TABLE, WS_FOLLOWING, WS_OFFICE, WS_RISE, WS_DONE };
// what changed: sat down at table four, left it, appeared across the desk, vanished, looked up, cut the night
enum WalterCue { WC_NONE, WC_SIT, WC_LEAVE, WC_OFFICE, WC_VANISH, WC_RISE, WC_CRASH };
constexpr float WALTER_CHANCE = 0.1f;
constexpr float WALTER_STARE = 2.6f;  // seconds of looking at him across the desk before he looks up

struct WalterInput {
  float hour = 0;         // in-game hours since midnight
  bool live = false;      // the night is still on (no jumpscare, no blackout, not 6 AM)
  bool seenOnCam = false; // CAM 2 is on screen and he's in its picture
  bool dining = false;    // the dining cam is the one on screen
  bool tabletDown = false, tabletUp = false;
  bool looking = false;   // he's in the middle of your view across the desk
};

class WalterEvent {
 public:
  WalterStage stage = WS_OFF;
  float at = 2.5f;  // when he sits down at table four (in-game hours)
  // roll for tonight
  void arm(int night, float roll, float when) {
    stage = night >= 2 && roll < WALTER_CHANCE ? WS_WAITING : WS_OFF;
    at = 2 + when * 2.5f;
    t = seenT = lookT = awayT = 0;
  }
  // tests: he's at table four right now
  WalterCue force() { stage = WS_TABLE; t = seenT = lookT = awayT = 0; return WC_SIT; }
  bool active() const { return stage != WS_OFF && stage != WS_DONE; }
  WalterCue update(float dt, const WalterInput& s);

 private:
  float t = 0, seenT = 0, lookT = 0, awayT = 0;
};

enum GhostPose { GP_STAND, GP_TABLE, GP_WAIT };

class Ghost {
 public:
  Character* c = nullptr;
  float lift = 0;      // 0 = head bowed .. 1 = looking straight at you (eases there)
  float eyes = 1;      // eye brightness (1 = a faint glint, 3 = flaring)
  float glow = 1;      // how much he glows by himself
  float cover = 0.82f; // how much of him is drawn (the stipple keeps this share of pixels)
  float lookYaw = 0, lookPitch = 0;  // the head turned toward something (rad): yaw + = his left, pitch + = down
  GhostPose pose = GP_STAND;
  bool bind(Cast& cast);
  bool ready() const { return c != nullptr; }
  // feet (or chair) at x, z, facing yaw (0 = +z)
  void place(float x, float z, float yaw, GhostPose p, float y = 0);
  V3 headPos() const;  // between his eyes
  void update(float dt);
  bool visible() const { return c && c->visible; }
  void show(bool v) { if (c) c->visible = v; }

 private:
  float shown = 0, glitchT = 0, dropT = 0, hipsY = 0, floorY = 0;
  int head = -1, shaft = -1, crook = -1, hand = -1;
  std::vector<int> eyeMats, glowMats;
  Pose poses[3], lifted;
  int mEyeClose = -1, mEyeSorrow = -1, mBrwSorrow = -1, mMthDown = -1, mMthSorrow = -1, mEyeSurprised = -1, mBrwSurprised = -1, mMthO = -1;
  Pose currentPose() const;
  void hangCane();
};
