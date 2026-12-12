// The animatronics (characters/animatronic.ts), ported: assets/cast.tcc (tools/export/pack_cast.py) holds each
// one's node tree in her rest pose, the joints her skin hangs on, her materials (MToon look, PSX parts, glow
// sprites), the humanoid rig and her CastDef (pose, variants, faces). Character::update() is Animatronic.update():
// stiff pose + servo jitter + twitches + the idle head tilt + motions (gaits and idles) + the look-at servo, then
// the face morphs, the jaw, the wind-up key, the flickering eye glow and anything hanging from her.
#pragma once
#include "gl.h"
#include "mathx.h"
#include "scene.h"
#include <array>
#include <functional>
#include <string>
#include <vector>

// the coarse copies (Cast::load, buildLod): cell size as a share of her height, texture patches per unit, normal bins
struct LodLevel { float cell, uv, nrm; };
constexpr LodLevel LOD_LEVELS[2] = {{0.03f, 16, 1.0f}, {0.05f, 8, 0.7f}};
constexpr int CAST_VSTRIDE = 40;  // pos 3f, normal 3f, uv 2f, joints 4ub, weights 4ub
constexpr int CAST_JMAX = 32;

enum Motion { M_STILL, M_BREATHE, M_WALK, M_STIFF, M_CREEP, M_IDOL, M_SKATE, M_RUN, M_SWAY, M_TAP, M_KNOCK, M_PEEK, M_FLINCH, M_ROCK, M_READY };

struct E3 { float x = 0, y = 0, z = 0; };
using Pose = std::vector<std::pair<int, E3>>;  // humanoid bone id -> Euler (VRM 1.0 axes, as in cast.ts)

struct CastMaterial {
  int kind = 0, side = 0, flags = 0;  // kind: 0 MToon, 1 PSX, 2 sprite; flags: 1 unlit 2 transparent 4 depthWrite 8 fog 16 additive 32 emissive=map 64 decal
  V3 color{1, 1, 1}, shade, emissive;
  float emissiveIntensity = 1, shift = 0, toony = 0, opacity = 1, cutoff = 0;
  int tex = -1;
  int emisTex = -1;  // an emission map of its own (MToon multiplies emissive by it), or -1
};
struct CastDraw {
  int mat = 0;
  std::vector<uint16_t> joints;
  GLuint vbo = 0, ibo = 0;
  uint32_t nv = 0, ni = 0;
  V3 bmin, bmax;
  std::vector<uint8_t> verts;                           // morphing draws keep their vertices to re-blend
  std::vector<std::pair<int, std::vector<float>>> morphs;
  std::vector<float> lastW;
  // coarser copies for when she's small on screen (none for faces, which morph): CastRenderer picks one by her size
  struct Lod { GLuint vbo = 0, ibo = 0; uint32_t nv = 0, ni = 0; } lod[2];
};
struct CastNode { int parent = -1; V3 pos, scale{1, 1, 1}; Quat quat; bool visible = true; };
struct Hanger { int obj, anchor; bool level; float sx = 0, sy = 0, vx = 0, vy = 0; V3 last; bool hasLast = false; };
struct SpringCollider { int node; int type; bool inside; V3 offset, tail; float radius; };
struct SpringJoint {
  int bone, child, center;
  float hitRadius, stiffness, gravityPower, dragForce;
  V3 gravityDir, childPos, axis;
  std::vector<int> colliders;
  // state
  Quat initialRot; M4 initialLocal; V3 currentTail, prevTail; float boneLength = 0; bool init = false;
};

struct Character {
  std::string id;
  bool vrm0 = true;
  float lift = 0;
  V3 eyeColor;
  std::vector<CastNode> rest, nodes;
  std::vector<M4> world;
  std::vector<std::pair<int, M4>> joints;
  std::vector<CastMaterial> mats;
  std::vector<CastDraw> draws;
  struct Sprite { int node, mat; float size; float opacity = 1; };
  std::vector<Sprite> sprites;
  struct Bone { int node = -1; Quat pw, br; };
  std::vector<Bone> humanoid;        // by humanoid bone id
  std::vector<Quat> norm;            // normalised rig rotations (persist between frames, like three-vrm's)
  int jaw = 0, key = 0, headC = 0, headF = 0, headE = 0, vrmScene = 0;
  E3 jawEuler, keyEuler;
  std::vector<int> glows;
  std::vector<Hanger> hangers;
  V3 eyeL, eyeR;
  Pose basePose;
  struct Variant { std::string name; bool hasRootY; float rootY; Pose pose; };
  std::vector<Variant> variants;
  std::vector<std::pair<int, float>> expr, scream;
  std::vector<int> twitchBones;
  std::vector<SpringCollider> colliders;
  std::vector<V3> colPos, colSeg;  // springUpdate's colliders in world space this update (centre, capsule axis)
  std::vector<char> colOnSpring;   // a collider on a spring bone moves during the update: placed per check
  std::vector<SpringJoint> springs;
  std::vector<float> morphW;         // current face weights by morph id
  std::vector<std::pair<std::string, int>> extras;  // named nodes / materials (Walter's head, cane parts, eye and glow materials)
  int extra(const char* name) const { for (auto& e : extras) if (e.first == name) return e.second; return -1; }
  bool ghost = false;                // Walter: game.cpp drives him (ghost.h), not Animatronic.update
  float ghostCover = 1, ghostShiftX = 0, ghostShiftY = 0;  // his stipple: share of pixels drawn, and the pattern's crawl
  int closeR = 0, closeL = 1;

  // ---- Animatronic state ----
  bool visible = false;
  float lagDt = 0;        // animation time she's owed: Game::frame animates her every other frame while the last frame's
                          // camera could see her, every 4th frame otherwise; the renderer catches her up first if a
  bool onScreen = false;  // new view finds her (onScreen: the last frame's camera could see her)
  V3 rootPos;
  float rootYaw = 0;
  float scream_ = 0, glow = 1, lookSpeed = 0.8f, moveSpeed = 0;
  bool twitchOn = true, hasLook = false;
  V3 lookTarget;
  Motion motion = M_BREATHE;
  std::string variant;
  Pose pose;
  float rootY = 0;

  void setVariant(const std::string& name);
  void place(float x, float z, float yaw, float y = 0);
  void setFoot(float x, float z, float yaw, float floorY = 0);
  void moveTo(float x, float z, float yaw);
  // set the root directly (the jumpscare holds her in front of the camera)
  void setRoot(const V3& p, float yaw) { nodes[0].pos = p; nodes[0].quat = quatEuler(0, yaw, 0, "XYZ"); rootPos = p; rootYaw = yaw; }
  void knock() { knockT = 0; }
  void snapLook() { for (int i = 0; i < 8; i++) aim(1); }
  void update(float dt);
  void computeWorld();
  V3 nodeWorldPos(int n) const { const M4& m = world[n]; return V3(m.m[12], m.m[13], m.m[14]); }

  // internals (public for the renderer / tools)
  struct Twitch { int bone; E3 off; float t, dur; };
  std::vector<Twitch> twitches;
  float nextTwitch = 1, jitterT = 0, keyPhase = 0, blinkT = 3, lookX = 0, lookY = 0, lookTick = 0, tilt = 0, tiltTarget = 0, tiltT = 3,
        phase = 0, motionT = 0, knockT = -1;
  Pose jitter;
  void applyPose(const Pose& p);
  void humanoidUpdate();
  void aim(float maxStep);
  Pose lookPose(const Pose& base) const;
  void motionPose(Pose& out, float& bob, float& slide) const;
  void springReset();
  void springUpdate(float dt);
  void setMorph(int id, float w);
  int boneId(const char* name) const;
  const std::vector<std::string>* boneNames = nullptr;
};

class Cast {
 public:
  std::vector<Texture> textures;
  std::vector<Character> chars;
  std::vector<std::string> morphNames, boneNames;
  bool load(const std::vector<uint8_t>& data);
  // (1.0.5) the same in steps: beginLoad, then loadStep until it says it's done (ok tells how it went)
  bool beginLoad(const std::vector<uint8_t>& data);
  bool loadStep();
  bool ok = false;
  Character* get(const std::string& id) { for (auto& c : chars) if (c.id == id) return &c; return nullptr; }
  int morph(const std::string& n) const { for (size_t i = 0; i < morphNames.size(); i++) if (morphNames[i] == n) return (int)i; return -1; }

 private:
  struct Loading;
  Loading* loading = nullptr;
};

// draws the cast into the current target (called by the Renderer after the building)
class CastRenderer {
 public:
  bool init();
  void draw(Cast& cast, const Scene& scene, const M4& view, const M4& proj, const V3& camPos, const V3& camRight, const V3& camUp,
            float snapX, float snapY, bool transparentPass);
  void drawSprites(Cast& cast, const M4& view, const M4& proj, const V3& camRight, const V3& camUp);
  int drawsLastFrame = 0;
  GLuint whiteTex = 0;
  std::function<bool(const V3&, const V3&)> canSee;  // the renderer's extra cull for this view (the office's walls), or empty
  // the coarse copies: the first when she's under LOD_PX[0] pixels tall in the target, the coarser one under LOD_PX[1]
  // (lodMode 1; the desktop build's TINHEART_LOD=0 never uses them, 2 or 3 always the first or the second)
  static constexpr float LOD_PX[2] = {110, 60};
  int lodMode = 1;
  float resW = 360, resH = 272;  // the target being drawn into (for Walter's stipple)

 private:
  struct Prog {
    GLuint id = 0;
    GLint aPos, aNrm, aUv, aJ, aW, uBones, uVP, uV, uLP[4], uLC[4], uAmbient, uLit, uShade, uToon, uMode, uSnap, uFog, uFogColor, uFogOn,
        uTex, uEmis, uEmisMap, uEmisTex, uOpacity, uCutoff, uGhost, uRes;
  } p;
  GLuint sprProg = 0, sprVbo = 0;
  GLint sPos, sUv, sTex, sCol;
};
