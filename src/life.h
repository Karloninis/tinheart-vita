// Life on the camera feeds (cameras/life.ts). The cast notice the lens: on a feed you're watching one may slowly lift
// her head and stare into it, eyes a little brighter. While a feed isn't watched one may start (or stop) staring, so
// a second look doesn't quite match the first. At a door or the window they look straight at you in the office.
#pragma once
#include "ai.h"
#include "cast.h"

struct LifeCast { AgentId id; Character* ch; std::string key; Room room; bool free; };

class CamLife {
 public:
  void reset() { for (auto& l : st) l.on = false; }
  // watched: the room on the tablet right now (R_COUNT if none); eye: the guard's head in the office
  void update(float dt, const std::vector<LifeCast>& cast, Room watched, const V3& eye) {
    for (const LifeCast& c : cast) {
      Character& ch = *c.ch;
      Life& L = st[c.id];
      if (!c.free || !ch.visible) { ch.hasLook = false; L.on = false; continue; }
      if (!L.on || L.key != c.key) {
        // she was just placed somewhere new: remember the spot
        L = Life();
        L.on = true; L.key = c.key;
      }
      if (c.room == R_WESTDOOR || c.room == R_EASTDOOR || c.room == R_WINDOW) {
        ch.hasLook = true; ch.lookTarget = eye; ch.lookSpeed = 1.4f; ch.glow = 1;
        continue;
      }
      const CamPos* cam = nullptr;
      for (auto& cp : CAM_POS) if (cp.room == c.room) cam = &cp;
      V3 lens = cam ? V3(cam->pos[0], cam->pos[1], cam->pos[2]) : V3();
      if (watched == c.room) {
        // you just flipped to her feed: she may notice you in a moment
        if (L.unseen > 1.5f) L.stareIn = !L.stare && frand() < 0.4f ? 1 + frand() * 3.5f : -1;
        L.unseen = 0;
        L.watched += dt;
        if (!L.stare && L.stareIn >= 0 && L.watched > L.stareIn) L.stare = true;
        if (!L.stare && L.watched > 7 && frand() < dt * 0.15f) L.stare = true;  // watch her long enough and she looks back
        ch.lookSpeed = 0.7f;
      } else {
        L.watched = 0;
        L.unseen += dt;
        if (L.unseen > 2 && frand() < dt * 0.3f && cam && frand() >= 0.4f) {
          // something changes while nobody's watching: she starts (or stops) staring at the lens
          L.stare = !L.stare && frand() < 0.75f;
          ch.hasLook = L.stare; ch.lookTarget = lens;
          if (L.stare) ch.snapLook();
        }
      }
      ch.hasLook = L.stare && cam; ch.lookTarget = lens;
      ch.glow = L.stare && watched == c.room ? 1.6f : 1;
    }
  }

 private:
  struct Life { bool on = false; std::string key; bool stare = false; float stareIn = -1, watched = 0, unseen = 0; };
  Life st[A_COUNT];
};
