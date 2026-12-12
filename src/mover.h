// Moves the cast for real instead of teleporting (characters/mover.ts): when the AI sends one to a new spot she walks
// there through the doorways (skates, creeps, runs) with a gait cycle, so you see her cross the camera feeds; at a
// door or the window she rushes the last stretch. Corners are rounded and she steers into turns. Standing still she
// idles in character; Parfait strolls the stage, Goma fidgets in the dressing room, and between camera checks the
// others shift a step.
#pragma once
#include "ai.h"
#include "cast.h"

struct MoveTarget { Room room; float x, z, yaw, y; std::string variant; int spot; };

class Mover {
 public:
  bool lit = false;               // set each frame: Goma is caught in the hall light
  bool crowded[R_COUNT] = {};     // rooms with someone else in them (no pottering about then)
  void reset(AgentId id) { st[id].on = false; }
  void resetAll() { for (auto& s : st) s.on = false; }
  void sprint(AgentId id, Character& ch, float x, float z, float yaw);
  float goTo(AgentId id, Character& ch, const MoveTarget& t);  // returns the travel time, s
  void update(AgentId id, Character& ch, float dt, Room watched);
  bool where(AgentId id, float& x, float& z, Room& room, bool& walking) const;

 private:
  struct P { float x, z; Room room; };
  struct St {
    bool on = false;
    float x = 0, z = 0, yaw = 0;
    Room room = R_STAGE;
    std::vector<P> path;
    float speed = 0;
    Motion gait = M_WALK;
    MoveTarget home{};
    float idleT = 0;
    int patrolI = 0;
    bool turning = false;
    float turnTo = 0;
  };
  St st[A_COUNT];
  void stroll(Character& ch, St& s, float tx, float tz, Motion gait, float speed);
  void ahead(const St& s, float dist, float& ax, float& az) const;
  void walk(AgentId id, Character& ch, St& s, float dt);
  void arrive(AgentId id, Character& ch, St& s);
  Motion idle(AgentId id, const MoveTarget& t) const;
};
