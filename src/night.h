// One night shift (game/night.ts): the 12 AM -> 6 AM clock and the power budget, and the café's old wiring
// (game/faults.ts): every minute or two a system trips and stays dead until RESET on the breaker box.
#pragma once
#include "mathx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

struct NightConfig {
  int night = 1;
  float hourSeconds = 60;  // real seconds per in-game hour
  float drainBase = 0.06f;  // % per second at idle (usage 1)
  float drainPer = 0.075f;  // extra % per second per additional usage bar
};
inline NightConfig nightConfig(int n) {
  NightConfig c;
  c.night = n;
  c.hourSeconds = n == 1 ? 60.0f : n == 2 ? 65.0f : 75.0f;
  c.drainBase = 0.06f + 0.006f * std::min(n, 6);
  c.drainPer = 0.075f;
  return c;
}

enum NightState { NS_RUNNING, NS_POWEROUT, NS_WON, NS_LOST };

struct Night {
  NightConfig cfg;
  float time = 0, power = 100;
  int usage = 1;
  NightState state = NS_RUNNING;
  Night() {}
  explicit Night(const NightConfig& c) : cfg(c) {}
  // extras = number of things in use besides the idle draw
  void update(float dt, int extras) {
    if (state == NS_WON || state == NS_LOST) return;
    time += dt;
    if (state == NS_RUNNING) {
      usage = 1 + extras;
      power = std::max(0.0f, power - (cfg.drainBase + cfg.drainPer * extras) * dt);
      if (power <= 0) state = NS_POWEROUT;
    } else usage = 0;
    if (hour() >= 6) state = NS_WON;
  }
  int hour() const { return (int)std::floor(time / cfg.hourSeconds); }
  float progress() const { return std::min(1.0f, time / (cfg.hourSeconds * 6)); }
  std::string clockLabel() const {
    int h = std::min(6, hour());
    char b[16];
    snprintf(b, sizeof b, "%d AM", h == 0 ? 12 : h);
    return b;
  }
};

enum FaultKind { F_NONE = -1, F_CAMS = 0, F_LIGHTS = 1, F_DOORS = 2, F_FIXED = 3 };
inline const char* faultName(int k) { return k == F_CAMS ? "CAMERA SYSTEM" : k == F_LIGHTS ? "HALL LIGHTS" : k == F_DOORS ? "SHUTTER MOTORS" : ""; }

struct Faults {
  bool enabled = false;
  int active = F_NONE;
  float rebootT = 0;  // seconds left on a reboot (0 = not rebooting)
  float nextT = 40 + frand() * 40;
  explicit Faults(bool on = false) : enabled(on) {}
  bool rebooting() const { return rebootT > 0; }
  bool down(int k) const { return active == k; }
  // returns the fault that just started, F_FIXED when a reboot finished, else F_NONE. avoid: systems not to break now
  int update(float dt, bool avoidDoors, bool avoidLights) {
    if (!enabled) return F_NONE;
    if (active != F_NONE) {
      if (rebootT > 0) {
        rebootT -= dt;
        if (rebootT <= 0) { rebootT = 0; active = F_NONE; nextT = 45 + frand() * 55; return F_FIXED; }
      }
      return F_NONE;
    }
    nextT -= dt;
    if (nextT > 0) return F_NONE;
    std::vector<int> kinds;
    kinds.push_back(F_CAMS);
    if (!avoidLights) kinds.push_back(F_LIGHTS);
    if (!avoidDoors) kinds.push_back(F_DOORS);
    active = kinds[std::min((int)kinds.size() - 1, (int)(frand() * kinds.size()))];
    return active;
  }
  // RESET pressed: starts the reboot if something is broken
  bool reset() {
    if (active == F_NONE || rebootT > 0) return false;
    rebootT = 4;
    return true;
  }
};
