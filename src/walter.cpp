#include "walter.h"
#include "platform.h"
#include <cmath>

// ======================================================================== the event (walter.ts)
WalterCue WalterEvent::update(float dt, const WalterInput& s) {
  if (!active()) return WC_NONE;
  if (!s.live && stage != WS_RISE) {
    bool shown = stage == WS_TABLE || stage == WS_OFFICE;
    stage = WS_DONE;
    return shown ? WC_VANISH : WC_NONE;
  }
  t += dt;
  switch (stage) {
    case WS_WAITING:
      if (s.hour >= at) { stage = WS_TABLE; t = 0; return WC_SIT; }
      return WC_NONE;
    case WS_TABLE:
      if (s.seenOnCam) seenT += dt;
      // seen: the moment the feed leaves him (another camera, or the tablet going down) he's gone from the table
      if (seenT >= 0.8f && !s.dining) { stage = WS_FOLLOWING; t = 0; return WC_LEAVE; }
      if (s.hour >= 5.5f) { stage = WS_DONE; return WC_VANISH; }
      return WC_NONE;
    case WS_FOLLOWING:
      if (s.tabletDown) { stage = WS_OFFICE; t = lookT = awayT = 0; return WC_OFFICE; }
      if (s.hour >= 5.8f) { stage = WS_DONE; return WC_NONE; }
      return WC_NONE;
    case WS_OFFICE:
      if (s.tabletUp) { stage = WS_DONE; return WC_VANISH; }
      if (s.looking) { lookT += dt; awayT = 0; } else awayT += dt;
      if (lookT >= WALTER_STARE) { stage = WS_RISE; t = 0; return WC_RISE; }
      // looking away works too, once you've seen him; never looking at all, he gives up after a while
      if ((lookT > 0.25f && awayT >= 1.4f) || t >= 9) { stage = WS_DONE; return WC_VANISH; }
      return WC_NONE;
    case WS_RISE:
      if (t >= 0.6f) { stage = WS_DONE; return WC_CRASH; }
      return WC_NONE;
    default: return WC_NONE;
  }
}

// ======================================================================== the ghost (ghost.ts)
namespace {
constexpr float SEAT_HIPS = 0.56f;  // hip height when sitting: a café chair's seat (0.48 m) plus the pelvis
float smooth(float e0, float e1, float v) { float k = clampf((v - e0) / (e1 - e0), 0, 1); return k * k * (3 - 2 * k); }
void addTo(Pose& p, int bone, float x, float y, float z) {
  if (bone < 0) return;
  for (auto& e : p) if (e.first == bone) { e.second.x += x; e.second.y += y; e.second.z += z; return; }
  E3 v; v.x = x; v.y = y; v.z = z;
  p.push_back({bone, v});
}
}  // namespace

bool Ghost::bind(Cast& cast) {
  c = cast.get("walter");
  if (!c) { plat::log("walter: not in the cast"); return false; }
  c->ghost = true; c->visible = false;
  head = c->extra("ghost.head"); shaft = c->extra("ghost.shaft"); crook = c->extra("ghost.crook");
  for (auto& e : c->extras) {
    if (e.first == "ghost.eye") eyeMats.push_back(e.second);
    else if (e.first == "ghost.glow") glowMats.push_back(e.second);
  }
  const char* names[3] = {"stand", "table", "wait"};
  for (int i = 0; i < 3; i++) for (auto& v : c->variants) if (v.name == names[i]) poses[i] = v.pose;
  for (auto& v : c->variants) if (v.name == "lifted") lifted = v.pose;
  int hb = c->boneId("hips"), rh = c->boneId("rightHand");
  if (hb >= 0 && hb < (int)c->humanoid.size() && c->humanoid[hb].node >= 0) {
    c->computeWorld();
    // in vrm.scene's frame at rest (rawJoints), like lm.J.hips
    hipsY = c->world[c->humanoid[hb].node].m[13] - c->world[c->vrmScene].m[13];
  }
  if (rh >= 0 && rh < (int)c->humanoid.size()) hand = c->humanoid[rh].node;
  mEyeClose = cast.morph("EYE_Close"); mEyeSorrow = cast.morph("EYE_Sorrow"); mBrwSorrow = cast.morph("BRW_Sorrow");
  mMthDown = cast.morph("MTH_Down"); mMthSorrow = cast.morph("MTH_Sorrow"); mEyeSurprised = cast.morph("EYE_Surprised");
  mBrwSurprised = cast.morph("BRW_Surprised"); mMthO = cast.morph("MTH_O");
  plat::log("walter: head %d, cane %d/%d, hand %d, %d eye + %d glow materials, hips %.3f", head, shaft, crook, hand, (int)eyeMats.size(),
            (int)glowMats.size(), hipsY);
  return head >= 0;
}

Pose Ghost::currentPose() const {
  Pose pz = poses[pose];
  if (pose == GP_WAIT) {
    // lerpPose(WAIT, LIFTED, smooth(0, 1, shown)): only LIFTED's bones move
    float k = smooth(0, 1, shown);
    for (auto& b : lifted) {
      bool found = false;
      for (auto& a : pz)
        if (a.first == b.first) {
          a.second.x += (b.second.x - a.second.x) * k; a.second.y += (b.second.y - a.second.y) * k; a.second.z += (b.second.z - a.second.z) * k;
          found = true;
        }
      if (!found) { E3 v; v.x = b.second.x * k; v.y = b.second.y * k; v.z = b.second.z * k; pz.push_back({b.first, v}); }
    }
  }
  if (lookYaw != 0 || lookPitch != 0) {
    addTo(pz, c->boneId("neck"), lookPitch * 0.4f, lookYaw * 0.4f, 0);
    addTo(pz, c->boneId("head"), lookPitch * 0.6f, lookYaw * 0.6f, 0);
  }
  return pz;
}

void Ghost::place(float x, float z, float yaw, GhostPose p, float y) {
  if (!c) return;
  pose = p;
  floorY = y;
  bool sit = p == GP_TABLE;
  c->nodes[0].pos = V3(x, y + (sit ? SEAT_HIPS - hipsY : 0), z);
  c->nodes[0].quat = quatEuler(0, yaw, 0, "XYZ");
  c->rootPos = c->nodes[0].pos; c->rootYaw = yaw;
  shown = lift;
  c->applyPose(currentPose());
  c->humanoidUpdate();
  c->computeWorld();
  c->springReset();
  for (int i = 0; i < 20; i++) { c->humanoidUpdate(); c->computeWorld(); c->springUpdate(1.0f / 30); }
  hangCane();
  c->computeWorld();
}

V3 Ghost::headPos() const { return c && head >= 0 ? c->nodeWorldPos(head) : V3(); }

// the cane goes from his right hand to the floor a little ahead of it (hidden when he's sitting)
void Ghost::hangCane() {
  if (shaft < 0 || crook < 0) return;
  if (pose == GP_TABLE || hand < 0) {
    c->nodes[shaft].scale = V3(0, 0, 0); c->nodes[crook].scale = V3(0, 0, 0);
    return;
  }
  c->computeWorld();
  V3 h = inverse(c->world[0]).point(c->nodeWorldPos(hand));
  V3 tt(h.x + 0.02f, floorY - c->nodes[0].pos.y, h.z + 0.07f);
  V3 d = h - tt;
  float len = length(d);
  V3 dn = normalize(d);
  Quat q = quatFromUnitVectors(V3(0, 1, 0), dn);
  c->nodes[shaft].scale = V3(1, len, 1);
  c->nodes[shaft].pos = tt + d * 0.5f;
  c->nodes[shaft].quat = q;
  c->nodes[crook].scale = V3(1, 1, 1);
  c->nodes[crook].pos = h + dn * 0.01f;
  c->nodes[crook].quat = q;
}

void Ghost::update(float dt) {
  if (!c) return;
  // the head comes up slowly, then all at once
  float d = lift - shown;
  shown += (d > 0 ? 1 : d < 0 ? -1 : 0) * std::fmin(std::fabs(d), dt * (lift > 0.5f ? 2.6f : 1.2f));
  c->applyPose(currentPose());
  c->humanoidUpdate();
  c->computeWorld();
  c->springUpdate(dt);
  hangCane();
  // an old, tired face: heavy lids, sad brows, the corners of the mouth down; looking up, the eyes go wide
  std::fill(c->morphW.begin(), c->morphW.end(), 0.0f);
  float k = smooth(0.2f, 1, shown);
  c->setMorph(mEyeClose, 0.4f * (1 - k)); c->setMorph(mEyeSorrow, 0.3f * (1 - k)); c->setMorph(mBrwSorrow, 0.6f * (1 - k));
  c->setMorph(mMthDown, 0.35f * (1 - k)); c->setMorph(mMthSorrow, 0.25f * (1 - k));
  c->setMorph(mEyeSurprised, k); c->setMorph(mBrwSurprised, 0.5f * k); c->setMorph(mMthO, 0.35f * k);
  for (int m : eyeMats) c->mats[m].emissiveIntensity = 1.4f * eyes * (frand() < 0.04f ? 0.3f : 1);
  float gl = glow * (0.85f + frand() * 0.15f);
  for (int m : glowMats) c->mats[m].emissive = V3(0.05f * gl, 0.062f * gl, 0.085f * gl);
  // he isn't quite there: the stipple crawls, drops out now and then, and the picture of him skips sideways
  c->ghostShiftX = std::floor(frand() * 3.999f); c->ghostShiftY = std::floor(frand() * 3.999f);
  dropT -= dt;
  if (dropT < -2 - frand() * 6) dropT = 0.05f + frand() * 0.12f;
  c->ghostCover = dropT > 0 ? 0.35f : std::fmin(1.0f, cover + (frand() - 0.5f) * 0.06f);
  glitchT -= dt;
  if (glitchT < -1.5f - frand() * 5) glitchT = 0.06f;
  c->nodes[c->vrmScene].pos.x = glitchT > 0 ? 0.035f : 0;
  c->computeWorld();
}
