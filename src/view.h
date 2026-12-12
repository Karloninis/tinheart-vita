// The seated guard's camera (office/view.ts), driven by the Vita's controls: the left stick (or d-pad) pans the
// way the mouse at the screen edge does, the stick's vertical adds the same few degrees of pitch, and dragging on
// the front touch screen turns the view like the game's touch drag. Screen shake is added on top and decays.
#pragma once
#include "mathx.h"
#include "platform.h"
#include "render.h"
#include <cmath>

struct OfficeView {
  const V3 EYE{0, 1.2f, 0.1f};
  float yaw = 0, pitch = 0, targetYaw = 0, maxYaw = 62 * 3.14159265f / 180, panSpeed = 3.0f, shake = 0;
  float dragX = -1;  // last touch x while dragging, -1 = not dragging
  CameraView cam;    // this frame's camera (update() sets it)
  V3 pos;            // and its position / forward direction
  Quat quat;

  OfficeView() { update(0, 0, Input(), false); }
  void look(float y) { yaw = targetYaw = y; }
  // turn toward a door (1 = left, -1 = right), e.g. when its hall light goes on
  void glance(int dir) { targetYaw = dir * maxYaw; }
  void nudge(float dYaw) { targetYaw = clampf(targetYaw + dYaw, -maxYaw, maxYaw); }

  // steer = false: the tablet is up (the pad belongs to it), only the pitch settles
  void update(float dt, float t, const Input& in, bool steer) {
    float v = 0;
    if (steer) {
      float sx = in.lx, a = std::fabs(sx);
      if (a > 0) v = -(sx < 0 ? -1 : 1) * std::pow(a, 1.4f) * panSpeed;
      if (in.held & B_LEFT) v = panSpeed * 0.8f;
      if (in.held & B_RIGHT) v = -panSpeed * 0.8f;
      // touch drag: a full screen width turns ~1.6 rad
      if (in.touches > 0) {
        if (dragX >= 0) targetYaw = clampf(targetYaw + (in.tx[0] - dragX) / plat::SCREEN_W * 1.6f, -maxYaw, maxYaw);
        dragX = in.tx[0];
      } else dragX = -1;
    } else dragX = -1;
    targetYaw = clampf(targetYaw + v * dt, -maxYaw, maxYaw);
    float targetPitch = (-2 + (steer ? -in.ly : 0) * 5) * 3.14159265f / 180;
    float k = 1 - std::exp(-dt * 10);
    yaw += (targetYaw - yaw) * k;
    pitch += (targetPitch - pitch) * k;
    float bob = std::sin(t * 1.7f) * 0.004f, sx = 0, sy = 0, sr = 0;
    if (shake > 0) {
      float s = shake < 1 ? shake : 1;
      sx = (frand() - 0.5f) * 0.06f * s; sy = (frand() - 0.5f) * 0.06f * s; sr = (frand() - 0.5f) * 0.04f * s;
      shake = std::fmax(0.0f, shake - dt * 2.5f);
    }
    pos = V3(EYE.x, EYE.y + bob, EYE.z);
    quat = quatEuler(pitch + sy, yaw + sx, sr, "YXZ");
    cam.world = M4::trs(pos, quat, V3(1, 1, 1));
    cam.fov = 66;
  }
  const CameraView& camera() const { return cam; }
};
