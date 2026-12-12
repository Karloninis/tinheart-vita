// The security tablet (cameras/system.ts): 8 CCTV cams at half resolution, a flip, static bursts on switching and
// each camera sweeping slowly left and right, pausing at the ends.
#pragma once
#include "scene.h"
#include "render.h"
#include "ai.h"
#include <cmath>
#include <vector>

struct CamSystem {
  bool up = false;
  float anim = 0;   // 0 down .. 1 up
  int current = 1;  // CAM 2, the dining hall
  float burst = 0;
  std::vector<Quat> base;
  std::vector<float> sweep;
  std::vector<Room> rooms;
  const Scene* s = nullptr;

  void bind(const Scene& sc) {
    s = &sc;
    for (const CamDef& c : sc.cams) {
      // three's lookAt for cameras: -z looks at the target
      V3 z = normalize(c.pos - c.look), x = normalize(cross(V3(0, 1, 0), z)), y = cross(z, x);
      M4 m;
      m(0, 0) = x.x; m(0, 1) = y.x; m(0, 2) = z.x;
      m(1, 0) = x.y; m(1, 1) = y.y; m(1, 2) = z.y;
      m(2, 0) = x.z; m(2, 1) = y.z; m(2, 2) = z.z;
      base.push_back(quatFromMatrix(m));
      sweep.push_back(frand() * 6.2831853f);
      rooms.push_back(roomByName(c.room));
    }
  }
  static Quat quatFromMatrix(const M4& m) {
    Quat q;
    float tr = m(0, 0) + m(1, 1) + m(2, 2);
    if (tr > 0) {
      float s4 = 0.5f / std::sqrt(tr + 1.0f);
      q.w = 0.25f / s4; q.x = (m(2, 1) - m(1, 2)) * s4; q.y = (m(0, 2) - m(2, 0)) * s4; q.z = (m(1, 0) - m(0, 1)) * s4;
    } else if (m(0, 0) > m(1, 1) && m(0, 0) > m(2, 2)) {
      float s4 = 2.0f * std::sqrt(1.0f + m(0, 0) - m(1, 1) - m(2, 2));
      q.w = (m(2, 1) - m(1, 2)) / s4; q.x = 0.25f * s4; q.y = (m(0, 1) + m(1, 0)) / s4; q.z = (m(0, 2) + m(2, 0)) / s4;
    } else if (m(1, 1) > m(2, 2)) {
      float s4 = 2.0f * std::sqrt(1.0f + m(1, 1) - m(0, 0) - m(2, 2));
      q.w = (m(0, 2) - m(2, 0)) / s4; q.x = (m(0, 1) + m(1, 0)) / s4; q.y = 0.25f * s4; q.z = (m(1, 2) + m(2, 1)) / s4;
    } else {
      float s4 = 2.0f * std::sqrt(1.0f + m(2, 2) - m(0, 0) - m(1, 1));
      q.w = (m(1, 0) - m(0, 1)) / s4; q.x = (m(0, 2) + m(2, 0)) / s4; q.y = (m(1, 2) + m(2, 1)) / s4; q.z = 0.25f * s4;
    }
    return q;
  }
  void toggle() { up = !up; if (up) burst = 0.3f; }
  void select(int i) {
    int n = (int)base.size();
    i = ((i % n) + n) % n;
    if (i != current) { current = i; burst = 0.35f; }
  }
  bool viewing() const { return up && anim >= 1; }
  Room room() const { return current < (int)rooms.size() ? rooms[current] : R_COUNT; }  // the room on the current cam
  // a burst of static on the current feed (an animatronic just moved in or out of view)
  void disturb(Room r, float amount = 0.6f) { if (viewing() && room() == r) burst = std::fmax(burst, amount); }
  float staticAmount() const { return std::fmin(1.0f, burst / 0.3f) * 0.9f + 0.03f; }
  void update(float dt) {
    anim = clampf(anim + (up ? dt : -dt) / 0.22f, 0, 1);
    burst = std::fmax(0.0f, burst - dt);
  }
  CameraView camera(float t) const { return cameraOf(current, t); }
  CameraView cameraOf(int i, float t) const {
    const CamDef& c = s->cams[i];
    float sv = std::sin(t * 0.25f + sweep[i]);
    float yaw = 9 * 3.14159265f / 180 * (sv < 0 ? -1 : 1) * std::fmin(1.0f, std::fabs(sv) * 1.6f);
    Quat q = quatMul(quatEuler(0, yaw, 0, "XYZ"), base[i]);
    CameraView v;
    v.world = M4::trs(c.pos, q, V3(1, 1, 1));
    v.fov = 72; v.farZ = 30;
    return v;
  }
  static void fx(PostFx& f, float staticAmt) {  // camFx
    f.vignette = 0.55f; f.grain = 0.14f; f.scan = 0.28f; f.roll = 0.3f; f.chroma = 1.2f; f.jitter = 1; f.warp = 0.7f;
    f.staticAmt = staticAmt; f.tint = V3(0.92f, 1.0f, 0.94f);
  }
  static void officeFx(PostFx& f) {
    f.vignette = 0.45f; f.grain = 0.05f; f.scan = 0; f.roll = 0; f.chroma = 0; f.jitter = 0; f.warp = 0; f.staticAmt = 0;
    f.tint = V3(1, 1, 1);
  }
};
