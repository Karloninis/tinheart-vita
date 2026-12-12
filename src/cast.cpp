#include "cast.h"
#include "platform.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

static const float PI = 3.14159265f;

// ======================================================================== loading
namespace {
struct R {
  const uint8_t* p;
  const uint8_t* e;
  bool ok = true;
  template <class T> T get() { T v{}; if (p + sizeof(T) > e) { ok = false; return v; } std::memcpy(&v, p, sizeof(T)); p += sizeof(T); return v; }
  float f() { return get<float>(); }
  V3 v3() { V3 v; v.x = f(); v.y = f(); v.z = f(); return v; }
  Quat q() { Quat o; o.x = f(); o.y = f(); o.z = f(); o.w = f(); return o; }
  std::string str() { uint16_t n = get<uint16_t>(); if (p + n > e) { ok = false; return {}; } std::string s((const char*)p, n); p += n; return s; }
  const uint8_t* take(size_t n) { if (p + n > e) { ok = false; return nullptr; } const uint8_t* q = p; p += n; return q; }
};
Pose readPose(R& r) {
  Pose p;
  int n = r.get<uint8_t>();
  for (int i = 0; i < n; i++) { int b = r.get<uint8_t>(); E3 e; e.x = r.f(); e.y = r.f(); e.z = r.f(); p.push_back({b, e}); }
  return p;
}
}  // namespace

namespace {
// The coarse copy of a draw: vertices that fall in the same cell merge into one (the first of them stands for the
// rest), and triangles that collapse go. A cell is a cube of the given size, a rough normal direction (so the two
// sides of a thin skirt or ribbon stay apart), a patch of the texture (so seams stay) and the vertex's main joint (so
// parts that move apart stay apart).
void buildLod(const uint8_t* vb, const uint8_t* ib, uint32_t nv, uint32_t ni, float cell, float lodUv, float lodNrm,
              std::vector<uint8_t>& ov, std::vector<uint16_t>& oi) {
  std::unordered_map<uint64_t, uint16_t> cells;
  cells.reserve(nv * 2);
  std::vector<uint16_t> remap(nv);
  ov.clear(); oi.clear();
  for (uint32_t i = 0; i < nv; i++) {
    const uint8_t* v = vb + (size_t)i * CAST_VSTRIDE;
    float f[8];
    std::memcpy(f, v, sizeof f);
    const uint8_t* jw = v + 32;  // 4 joints, then 4 weights
    int main = 0;
    for (int k = 1; k < 4; k++) if (jw[4 + k] > jw[4 + main]) main = k;
    auto q = [](float x, float s, int bits) { return (uint64_t)((int64_t)std::floor(x / s) & ((1 << bits) - 1)); };
    auto nb = [lodNrm](float x) { return (uint64_t)(std::lround(x * lodNrm) + 2) & 7; };  // -2..2 -> 0..4
    uint64_t key = q(f[0], cell, 11) | q(f[1], cell, 11) << 11 | q(f[2], cell, 11) << 22 | nb(f[3]) << 33 | nb(f[4]) << 36 |
                   nb(f[5]) << 39 | q(f[6], 1.0f / lodUv, 7) << 42 | q(f[7], 1.0f / lodUv, 7) << 49 | (uint64_t)jw[main] << 56;
    auto it = cells.find(key);
    if (it == cells.end()) {
      uint16_t n = (uint16_t)(ov.size() / CAST_VSTRIDE);
      ov.insert(ov.end(), v, v + CAST_VSTRIDE);
      cells.emplace(key, n);
      remap[i] = n;
    } else remap[i] = it->second;
  }
  for (uint32_t t = 0; t + 2 < ni; t += 3) {
    uint16_t a, b, c;
    std::memcpy(&a, ib + t * 2, 2); std::memcpy(&b, ib + t * 2 + 2, 2); std::memcpy(&c, ib + t * 2 + 4, 2);
    if (a >= nv || b >= nv || c >= nv) continue;
    uint16_t A = remap[a], B = remap[b], C = remap[c];
    if (A == B || B == C || A == C) continue;
    oi.push_back(A); oi.push_back(B); oi.push_back(C);
  }
}
}  // namespace

// (1.0.5) the cast loads in steps so the start-up screens keep moving: the header first, then the textures a few MB at a
// time, then one character per step (each builds its far copies, the slow part)
struct Cast::Loading {
  std::vector<uint8_t> data;
  R r{nullptr, nullptr};
  uint32_t version = 0, texLeft = 0;
  int charsLeft = -1;  // -1 = the character count isn't read yet
};

bool Cast::load(const std::vector<uint8_t>& data) {
  if (!beginLoad(data)) return false;
  while (!loadStep()) {}
  return ok;
}

bool Cast::beginLoad(const std::vector<uint8_t>& data) {
  delete loading;
  loading = nullptr;
  ok = false;
  if (data.size() < 8 || std::memcmp(data.data(), "TCC1", 4)) { plat::log("cast: bad file"); return false; }
  loading = new Loading();
  Loading& L = *loading;
  L.data = data;
  std::memcpy(&L.version, L.data.data() + 4, 4);
  L.r = R{L.data.data() + 8, L.data.data() + L.data.size()};
  R& r = L.r;
  int nm = r.get<uint8_t>();
  for (int i = 0; i < nm; i++) morphNames.push_back(r.str());
  int nb = r.get<uint8_t>();
  for (int i = 0; i < nb; i++) boneNames.push_back(r.str());
  L.texLeft = r.get<uint32_t>();
  return true;
}

bool Cast::loadStep() {
  if (!loading) return true;
  Loading& L = *loading;
  R& r = L.r;
  const uint32_t version = L.version;
  if (L.texLeft > 0 && r.ok) {
    size_t budget = 0;
    while (L.texLeft > 0 && r.ok && budget < (3u << 20)) {
      L.texLeft--;
      Texture t;
      t.name = r.str();
      t.w = r.get<uint16_t>(); t.h = r.get<uint16_t>();
      uint8_t ws = r.get<uint8_t>(), wt = r.get<uint8_t>(), filt = r.get<uint8_t>();
      r.get<uint8_t>();
      const uint8_t* px = r.take((size_t)t.w * t.h * 4);
      if (!px) break;
      glGenTextures(1, &t.id);
      glBindTexture(GL_TEXTURE_2D, t.id);
      glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t.w, t.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
      GLint fl = filt ? GL_LINEAR : GL_NEAREST;
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fl);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fl);
      auto wrap = [](uint8_t w) { return w == 0 ? GL_REPEAT : w == 2 ? GL_MIRRORED_REPEAT : GL_CLAMP_TO_EDGE; };
      // NPOT textures can't repeat on GLES2: clamp those (the VRoid atlases never rely on wrapping)
      bool pot = !(t.w & (t.w - 1)) && !(t.h & (t.h - 1));
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, pot ? wrap(ws) : GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, pot ? wrap(wt) : GL_CLAMP_TO_EDGE);
      textures.push_back(t);
      budget += (size_t)t.w * t.h * 4;
    }
    return false;
  }
  if (L.charsLeft < 0) {
    L.charsLeft = r.ok ? r.get<uint8_t>() : 0;
    return false;
  }
  if (L.charsLeft > 0 && r.ok) {
    L.charsLeft--;
    chars.emplace_back();
    Character& c = chars.back();
    c.boneNames = &boneNames;
    c.id = r.str();
    c.vrm0 = r.get<uint8_t>() != 0;
    c.lift = r.f();
    c.eyeColor = r.v3();
    int nn = r.get<uint16_t>();
    for (int i = 0; i < nn; i++) {
      CastNode n;
      n.parent = r.get<int16_t>();
      n.pos = r.v3(); n.quat = r.q(); n.scale = r.v3();
      n.visible = r.get<uint8_t>() != 0;
      c.rest.push_back(n);
    }
    c.nodes = c.rest;
    c.world.resize(nn);
    int nj = r.get<uint16_t>();
    for (int i = 0; i < nj; i++) {
      int node = r.get<uint16_t>();
      M4 inv;
      for (int k = 0; k < 16; k++) inv.m[k] = r.f();
      c.joints.push_back({node, inv});
    }
    int nmat = r.get<uint16_t>();
    for (int i = 0; i < nmat; i++) {
      CastMaterial m;
      m.kind = r.get<uint8_t>(); m.side = r.get<uint8_t>(); m.flags = r.get<uint8_t>();
      m.color = r.v3(); m.shade = r.v3(); m.emissive = r.v3();
      m.emissiveIntensity = r.f(); m.shift = r.f(); m.toony = r.f(); m.opacity = r.f(); m.cutoff = r.f(); r.f();
      m.tex = r.get<int32_t>();
      if (version >= 2) m.emisTex = r.get<int32_t>();
      c.mats.push_back(m);
    }
    int nd = r.get<uint16_t>();
    std::vector<std::pair<const uint8_t*, const uint8_t*>> drawSrc;  // each draw's vertices and indices in the file
    for (int i = 0; i < nd && r.ok; i++) {
      CastDraw d;
      d.mat = r.get<uint16_t>();
      int nmo = r.get<uint8_t>();
      int njl = r.get<uint16_t>();
      for (int k = 0; k < njl; k++) d.joints.push_back(r.get<uint16_t>());
      d.nv = r.get<uint32_t>(); d.ni = r.get<uint32_t>();
      d.bmin = r.v3(); d.bmax = r.v3();
      const uint8_t* vb = r.take((size_t)d.nv * CAST_VSTRIDE);
      const uint8_t* ib = r.take((size_t)d.ni * 2);
      if (d.ni % 2) r.take(2);
      if (!vb || !ib) break;
      for (int k = 0; k < nmo; k++) {
        int id = r.get<uint8_t>();
        const uint8_t* dp = r.take((size_t)d.nv * 12);
        if (!dp) break;
        std::vector<float> dl(d.nv * 3);
        std::memcpy(dl.data(), dp, d.nv * 12);
        d.morphs.push_back({id, dl});
      }
      if (nmo) d.verts.assign(vb, vb + (size_t)d.nv * CAST_VSTRIDE);
      glGenBuffers(1, &d.vbo);
      glBindBuffer(GL_ARRAY_BUFFER, d.vbo);
      glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)d.nv * CAST_VSTRIDE, vb, nmo ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
      glGenBuffers(1, &d.ibo);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d.ibo);
      glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)d.ni * 2, ib, GL_STATIC_DRAW);
      c.draws.push_back(std::move(d));
      drawSrc.push_back({vb, ib});
    }
    // the coarse copies (LOD_LEVELS), each kept only if it has at least a quarter fewer vertices than the last
    {
      float lo = 1e9f, hi = -1e9f;
      for (const auto& d : c.draws) { lo = std::min(lo, d.bmin.y); hi = std::max(hi, d.bmax.y); }
      float height = hi > lo ? hi - lo : 1.6f;
      uint32_t total = 0, kept[2] = {0, 0};
      std::vector<uint8_t> ov;
      std::vector<uint16_t> oi;
      for (size_t k = 0; k < c.draws.size() && k < drawSrc.size(); k++) {
        CastDraw& d = c.draws[k];
        total += d.nv;
        uint32_t last = d.nv;
        for (int l = 0; l < 2; l++) {
          if (d.morphs.empty()) {  // (faces keep every vertex: their morphs move them)
            buildLod(drawSrc[k].first, drawSrc[k].second, d.nv, d.ni, height * LOD_LEVELS[l].cell, LOD_LEVELS[l].uv, LOD_LEVELS[l].nrm, ov, oi);
            uint32_t lnv = (uint32_t)(ov.size() / CAST_VSTRIDE);
            if (!oi.empty() && lnv * 4 <= last * 3) {
              CastDraw::Lod& L = d.lod[l];
              L.nv = lnv; L.ni = (uint32_t)oi.size();
              glGenBuffers(1, &L.vbo);
              glBindBuffer(GL_ARRAY_BUFFER, L.vbo);
              glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)ov.size(), ov.data(), GL_STATIC_DRAW);
              glGenBuffers(1, &L.ibo);
              glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, L.ibo);
              glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)oi.size() * 2, oi.data(), GL_STATIC_DRAW);
              last = lnv;
            } else if (l == 1 && d.lod[0].ibo) d.lod[1] = d.lod[0];  // no coarser copy than the first: share it
          }
          kept[l] += last;
        }
      }
      plat::log("cast %s: %u vertices, far copies %u and %u", c.id.c_str(), total, kept[0], kept[1]);
    }
    int ns = r.get<uint8_t>();
    for (int i = 0; i < ns; i++) { Character::Sprite s; s.node = r.get<uint16_t>(); s.mat = r.get<uint16_t>(); s.size = r.f(); c.sprites.push_back(s); }
    c.humanoid.resize(boneNames.size());
    c.norm.assign(boneNames.size(), Quat());
    int nh = r.get<uint8_t>();
    for (int i = 0; i < nh; i++) {
      int b = r.get<uint8_t>();
      Character::Bone bo;
      bo.node = r.get<uint16_t>(); bo.pw = r.q(); bo.br = r.q();
      if (b < (int)c.humanoid.size()) c.humanoid[b] = bo;
    }
    c.jaw = r.get<uint16_t>(); c.key = r.get<uint16_t>(); c.headC = r.get<uint16_t>(); c.headF = r.get<uint16_t>();
    c.headE = r.get<uint16_t>(); c.vrmScene = r.get<uint16_t>();
    c.jawEuler.x = r.f(); c.jawEuler.y = r.f(); c.jawEuler.z = r.f();
    c.keyEuler.x = r.f(); c.keyEuler.y = r.f(); c.keyEuler.z = r.f();
    int ng = r.get<uint8_t>();
    for (int i = 0; i < ng; i++) c.glows.push_back(r.get<uint16_t>());
    int nhg = r.get<uint8_t>();
    for (int i = 0; i < nhg; i++) { Hanger h; h.obj = r.get<uint16_t>(); h.anchor = r.get<uint16_t>(); h.level = r.get<uint8_t>() != 0; c.hangers.push_back(h); }
    c.eyeL = r.v3(); c.eyeR = r.v3();
    c.basePose = readPose(r);
    int nv = r.get<uint8_t>();
    for (int i = 0; i < nv; i++) {
      Character::Variant v;
      v.name = r.str();
      v.hasRootY = r.get<uint8_t>() != 0;
      v.rootY = r.f();
      v.pose = readPose(r);
      c.variants.push_back(v);
    }
    for (auto* faces : {&c.expr, &c.scream}) {
      int n = r.get<uint8_t>();
      for (int i = 0; i < n; i++) { int id = r.get<uint8_t>(); float w = r.f(); faces->push_back({id, w}); }
    }
    int ntw = r.get<uint8_t>();
    for (int i = 0; i < ntw; i++) c.twitchBones.push_back(r.get<uint8_t>());
    int ncol = r.get<uint16_t>();
    for (int i = 0; i < ncol; i++) {
      SpringCollider sc;
      sc.node = r.get<uint16_t>(); sc.type = r.get<uint8_t>(); sc.inside = r.get<uint8_t>() != 0;
      sc.offset = r.v3(); sc.radius = r.f(); sc.tail = r.v3();
      c.colliders.push_back(sc);
    }
    int nsj = r.get<uint16_t>();
    for (int i = 0; i < nsj; i++) {
      SpringJoint j;
      j.bone = r.get<uint16_t>(); j.child = r.get<int16_t>(); j.center = r.get<int16_t>();
      j.hitRadius = r.f(); j.stiffness = r.f(); j.gravityPower = r.f(); j.gravityDir = r.v3(); j.dragForce = r.f();
      j.childPos = r.v3(); j.axis = r.v3();
      int nco = r.get<uint8_t>();
      for (int k = 0; k < nco; k++) j.colliders.push_back(r.get<uint16_t>());
      c.springs.push_back(j);
    }
    std::sort(c.springs.begin(), c.springs.end(), [](const SpringJoint& a, const SpringJoint& b) { return a.bone < b.bone; });
    if (version >= 2) {  // the nodes / materials the game's code drives, by name
      int nx = r.get<uint16_t>();
      for (int i = 0; i < nx && r.ok; i++) { std::string n = r.str(); int ix = r.get<uint16_t>(); c.extras.push_back({n, ix}); }
    }
    c.morphW.assign(morphNames.size(), 0);
    c.closeR = morph("EYE_Close_R"); c.closeL = morph("EYE_Close_L");
    c.pose = c.basePose;
    c.motionT = frand() * 10; c.keyPhase = frand(); c.tiltT = 2 + frand() * 4;
    c.computeWorld();
    return false;
  }
  size_t verts = 0, draws = 0;
  for (auto& c : chars) { draws += c.draws.size(); for (auto& d : c.draws) verts += d.nv; }
  plat::log("cast: %d characters, %d textures, %d draws, %d verts%s", (int)chars.size(), (int)textures.size(), (int)draws, (int)verts, r.ok ? "" : " (TRUNCATED)");
  ok = r.ok;
  delete loading;
  loading = nullptr;
  return true;
}

// ======================================================================== the animatronic
int Character::boneId(const char* name) const {
  for (size_t i = 0; i < boneNames->size(); i++) if ((*boneNames)[i] == name) return (int)i;
  return -1;
}

static void addTo(Pose& p, int bone, float x, float y, float z) {
  for (auto& e : p) if (e.first == bone) { e.second.x += x; e.second.y += y; e.second.z += z; return; }
  E3 v; v.x = x; v.y = y; v.z = z;
  p.push_back({bone, v});
}
static void addPose(Pose& a, const Pose& b) { for (auto& e : b) addTo(a, e.first, e.second.x, e.second.y, e.second.z); }

void Character::setVariant(const std::string& name) {
  variant = name;
  pose = basePose;
  rootY = 0;
  for (auto& v : variants) {
    if (v.name != name) continue;
    for (auto& e : v.pose) {  // { ...def.pose, ...variant.pose }
      bool found = false;
      for (auto& p : pose) if (p.first == e.first) { p.second = e.second; found = true; }
      if (!found) pose.push_back(e);
    }
    rootY = v.hasRootY ? v.rootY : 0;
  }
}

void Character::applyPose(const Pose& p) {
  for (auto& e : p) {
    if (e.first < 0 || e.first >= (int)norm.size()) continue;
    norm[e.first] = quatEuler(vrm0 ? -e.second.x : e.second.x, e.second.y, vrm0 ? -e.second.z : e.second.z, "XYZ");
  }
}

void Character::humanoidUpdate() {
  for (size_t b = 0; b < humanoid.size(); b++) {
    const Bone& h = humanoid[b];
    if (h.node < 0) continue;
    // three-vrm VRMHumanoidRig.update: raw = inv(PW) * normalised * PW * restRotation
    nodes[h.node].quat = quatMul(quatMul(quatMul(quatConj(h.pw), norm[b]), h.pw), h.br);
  }
}

void Character::computeWorld() {
  for (size_t i = 0; i < nodes.size(); i++) {
    const CastNode& n = nodes[i];
    M4 l = M4::trs(n.pos, n.quat, n.scale);
    world[i] = n.parent >= 0 ? affineMul(world[n.parent], l) : l;
  }
}

void Character::place(float x, float z, float yaw, float y) {
  nodes[0].pos = V3(x, y + rootY + lift, z);
  nodes[0].quat = quatEuler(0, yaw, 0, "XYZ");
  rootPos = nodes[0].pos; rootYaw = yaw;
  for (auto& h : hangers) h.hasLast = false;
  applyPose(pose);
  humanoidUpdate();
  computeWorld();
  springReset();
  for (int i = 0; i < 20; i++) { humanoidUpdate(); springUpdate(1.0f / 30); }
  computeWorld();
}

void Character::setFoot(float x, float z, float yaw, float floorY) {
  nodes[0].pos = V3(x, floorY + rootY + lift, z);
  nodes[0].quat = quatEuler(0, yaw, 0, "XYZ");
  rootPos = nodes[0].pos; rootYaw = yaw;
}

void Character::moveTo(float x, float z, float yaw) {
  nodes[0].pos.x = x; nodes[0].pos.z = z;
  nodes[0].quat = quatEuler(0, yaw, 0, "XYZ");
  rootPos = nodes[0].pos; rootYaw = yaw;
  for (auto& h : hangers) h.hasLast = false;
  computeWorld();
  springReset();
  for (int i = 0; i < 10; i++) { humanoidUpdate(); springUpdate(1.0f / 30); }
  computeWorld();
}

Pose Character::lookPose(const Pose& base) const {
  Pose p = base;
  float k = 1 - scream_;
  static int neck = -1, head = -1;
  if (neck < 0) { neck = boneId("neck"); head = boneId("head"); }
  addTo(p, neck, lookY * 0.4f * k, lookX * 0.4f * k, 0);
  addTo(p, head, lookY * 0.6f * k, lookX * 0.6f * k, tilt * k);
  return p;
}

void Character::aim(float maxStep) {
  if (!hasLook) return;
  computeWorld();
  V3 c = nodeWorldPos(headC), f = nodeWorldPos(headF) - c;
  V3 d = lookTarget - nodeWorldPos(headE);
  Quat qi = quatConj(nodes[0].quat);
  f = quatRotate(qi, f); d = quatRotate(qi, d);
  auto yawOf = [](const V3& v) { return std::atan2(v.x, v.z); };
  auto pitchOf = [](const V3& v) { return -std::atan2(v.y, std::sqrt(v.x * v.x + v.z * v.z)); };
  float ey = yawOf(d) - yawOf(f);
  ey = std::atan2(std::sin(ey), std::cos(ey));
  float ep = pitchOf(d) - pitchOf(f);
  if (maxStep < 1) { if (std::fabs(ey) < 0.02f) ey = 0; if (std::fabs(ep) < 0.02f) ep = 0; }
  lookX = clampf(lookX + clampf(ey, -maxStep, maxStep), -1.35f, 1.35f);
  lookY = clampf(lookY + clampf(ep, -maxStep, maxStep), -0.9f, 0.6f);
  if (maxStep >= 1) { applyPose(lookPose(pose)); humanoidUpdate(); }
}

void Character::motionPose(Pose& out, float& bob, float& slide) const {
  out.clear(); bob = 0; slide = 0;
  static int ids[20];
  static bool init = false;
  enum { HIPS, SPINE, CHEST, NECK, HEAD, LUL, RUL, LLL, RLL, LF, RF, LUA, RUA, LLA, RLA, RH };
  if (!init) {
    const char* n[] = {"hips", "spine", "chest", "neck", "head", "leftUpperLeg", "rightUpperLeg", "leftLowerLeg", "rightLowerLeg", "leftFoot", "rightFoot",
                       "leftUpperArm", "rightUpperArm", "leftLowerArm", "rightLowerArm", "rightHand"};
    for (int i = 0; i < 16; i++) ids[i] = boneId(n[i]);
    init = true;
  }
  auto put = [&](int b, float x, float y, float z) { addTo(out, ids[b], x, y, z); };
  float t = motionT, ph = phase, s = std::sin(ph), c = std::cos(ph);
  auto cycle = [&](float A, float K, float BL, float BR, float lean, float twist, float bb) {
    put(LUL, -A * s, 0, 0); put(RUL, A * s, 0, 0);
    put(LLL, K * std::fmax(0.0f, c), 0, 0); put(RLL, K * std::fmax(0.0f, -c), 0, 0);
    put(LF, -0.3f * K * std::fmax(0.0f, c), 0, 0); put(RF, -0.3f * K * std::fmax(0.0f, -c), 0, 0);
    put(LUA, BL * s, 0, 0); put(RUA, -BR * s, 0, 0);
    put(SPINE, lean, twist * s, 0); put(HIPS, 0, -twist * s, 0);
    bob = bb * std::cos(2 * ph);
  };
  switch (motion) {
    case M_WALK: cycle(0.42f, 0.55f, 0.3f, 0.3f, 0.04f, 0.08f, 0.018f); break;
    case M_STIFF: cycle(0.36f, 0.45f, 0, 0.14f, 0.02f, 0.03f, 0.01f); break;
    case M_CREEP: cycle(0.3f, 0.45f, 0.08f, 0.06f, 0.16f, 0.04f, 0.008f); break;
    case M_IDOL: cycle(0.4f, 0.5f, 0.35f, 0.2f, 0, 0.06f, 0.025f); put(HIPS, 0, 0, 0.1f * s); put(SPINE, 0, 0, -0.08f * s); put(HEAD, 0, 0, 0.08f * s); break;
    case M_RUN: cycle(0.75f, 1.05f, 0.65f, 0.65f, 0.25f, 0.12f, 0.03f); break;
    case M_SKATE: {
      float k = moveSpeed > 3 ? 1 : 0.6f;
      put(LUL, -0.3f * k, 0, 0.38f * std::fmax(0.0f, s) * k + 0.04f); put(RUL, -0.3f * k, 0, -0.38f * std::fmax(0.0f, -s) * k - 0.04f);
      put(LLL, 0.5f * k, 0, 0); put(RLL, 0.5f * k, 0, 0);
      put(SPINE, 0.3f + 0.2f * k, 0.12f * s, 0); put(LUA, 0.6f * s * k, 0, 0); put(RUA, -0.6f * s * k, 0, 0);
      bob = -0.04f * k + 0.008f * std::cos(2 * ph);
      break;
    }
    case M_BREATHE: put(CHEST, 0.025f * std::sin(t * 1.3f), 0, 0); put(SPINE, 0, 0, 0.015f * std::sin(t * 0.6f)); bob = 0.003f * std::sin(t * 1.3f); break;
    case M_SWAY: {
      float w = std::sin(t * 2.2f);
      put(HIPS, 0, 0, 0.1f * w); put(SPINE, 0, 0, -0.12f * w); put(HEAD, 0, 0, 0.14f * std::sin(t * 2.2f + 0.6f));
      put(RUA, -0.25f + 0.25f * std::sin(t * 4.4f), 0, 0); put(LUA, 0, 0, 0.12f * w);
      bob = 0.015f * std::fabs(w);
      break;
    }
    case M_TAP: {
      float u = std::fmod(t, 1.3f), tap = u < 0.5f ? std::fmax(0.0f, std::sin(u * PI * 4)) : 0;
      put(RUL, -0.06f * tap, 0, 0); put(RLL, 0.2f * tap, 0, 0); put(RF, -0.5f * tap, 0, 0); put(HEAD, 0, 0, 0.05f * std::sin(t * 0.8f));
      break;
    }
    case M_KNOCK: {
      float k = knockT >= 0 && knockT < 0.6f ? std::fmax(0.0f, std::sin(knockT * PI * 5)) : 0;
      put(RUA, -1.15f, 0, -0.35f); put(RLA, 0, 0.6f + 0.7f * k, 0); put(RH, 0, 0, 0.3f); put(SPINE, 0.06f, 0, 0);
      break;
    }
    case M_PEEK: {
      float p = 0.6f + 0.4f * std::sin(t * 0.7f);
      put(SPINE, 0.05f, 0, 0.2f * p); put(CHEST, 0, 0, 0.12f * p); put(NECK, 0, 0, 0.1f * p); put(HEAD, 0.05f, 0, 0.2f * p);
      break;
    }
    case M_FLINCH:
      put(LUA, -1.45f, 0, 0.75f); put(RUA, -1.0f, 0, -0.5f); put(LLA, 0, -1.3f, 0); put(HEAD, 0.3f, 0.2f, 0); put(SPINE, 0.22f, 0, 0);
      bob = -0.02f; slide = -0.06f;
      break;
    case M_ROCK: { float rr = std::sin(t * 1.7f); put(LUL, -0.04f * rr, 0, 0); put(RUL, 0.04f * rr, 0, 0); put(SPINE, 0.03f * rr, 0, 0); slide = 0.035f * rr; break; }
    case M_READY: bob = 0.012f * std::fabs(std::sin(t * 9)); slide = 0.02f * std::sin(t * 3); break;
    default: break;
  }
}

void Character::setMorph(int id, float w) { if (id >= 0 && id < (int)morphW.size()) morphW[id] = w; }

void Character::update(float dt) {
  // twitches: a joint snaps to an odd angle, holds, snaps back
  if (twitchOn) {
    nextTwitch -= dt;
    if (nextTwitch <= 0 && !twitchBones.empty()) {
      int bone = twitchBones[(int)(frand() * twitchBones.size()) % twitchBones.size()];
      const std::string& bn = (*boneNames)[bone];
      float a = (bn == "head" || bn == "neck") ? 0.4f : 0.3f;
      Twitch w;
      w.bone = bone; w.off.x = (frand() - 0.5f) * a; w.off.y = (frand() - 0.5f) * a * 1.4f; w.off.z = (frand() - 0.5f) * a;
      w.t = 0; w.dur = 0.15f + frand() * 1.1f;
      twitches.push_back(w);
      nextTwitch = 0.6f + frand() * 3.2f;
    }
  }
  Pose tw;
  for (auto it = twitches.begin(); it != twitches.end();) {
    it->t += dt;
    float k = it->t < 0.05f ? it->t / 0.05f : it->t > it->dur - 0.07f ? std::fmax(0.0f, (it->dur - it->t) / 0.07f) : 1;
    addTo(tw, it->bone, it->off.x * k, it->off.y * k, it->off.z * k);
    if (it->t >= it->dur) it = twitches.erase(it); else ++it;
  }
  // servo jitter on the neck, head and hands, 15 Hz
  jitterT -= dt;
  if (jitterT <= 0) {
    jitterT = 1.0f / 15;
    auto j = []() { return (frand() - 0.5f) * 0.012f; };
    static int neck = -1, head = -1, lh = -1, rh = -1;
    if (neck < 0) { neck = boneId("neck"); head = boneId("head"); lh = boneId("leftHand"); rh = boneId("rightHand"); }
    jitter.clear();
    addTo(jitter, neck, j(), j(), j()); addTo(jitter, head, j(), j(), j()); addTo(jitter, lh, j(), 0, j()); addTo(jitter, rh, j(), 0, j());
  }
  // idle head tilt drifts to a new angle every few seconds
  tiltT -= dt;
  if (tiltT <= 0) { tiltT = 2.5f + frand() * 5; tiltTarget = frand() < 0.35f ? 0 : (frand() - 0.5f) * 0.55f; }
  tilt += clampf(tiltTarget - tilt, -dt * 0.3f, dt * 0.3f);
  if (!hasLook) { float k = std::fmax(0.0f, 1 - dt * 1.2f); lookX *= k; lookY *= k; }
  // motion: gaits advance with distance walked, idles with time
  motionT += dt;
  float stride = motion == M_WALK ? 0.55f : motion == M_STIFF ? 0.5f : motion == M_CREEP ? 0.4f : motion == M_IDOL ? 0.55f : motion == M_RUN ? 0.9f : motion == M_SKATE ? 1.5f : 0;
  if (stride > 0) phase += dt * PI * moveSpeed / stride;
  if (knockT >= 0) { knockT += dt; if (knockT > 0.7f) knockT = -1; }
  Pose mp;
  float bob = 0, slide = 0;
  if (scream_ <= 0) motionPose(mp, bob, slide);
  nodes[vrmScene].pos = V3(0, bob, slide);
  Pose full = pose;
  addPose(full, jitter); addPose(full, tw); addPose(full, mp);
  applyPose(lookPose(full));
  humanoidUpdate();
  computeWorld();
  springUpdate(dt);
  // the look-at servo steps 12 times a second
  lookTick -= dt;
  bool headTwitch = false;
  for (auto& w : twitches) { const std::string& bn = (*boneNames)[w.bone]; if (bn == "head" || bn == "neck") headTwitch = true; }
  if (hasLook && lookTick <= 0 && !headTwitch) { lookTick = 1.0f / 12; aim(lookSpeed / 12); }

  // face (after the rig, like after vrm.update)
  std::fill(morphW.begin(), morphW.end(), 0.0f);
  float s = scream_;
  for (auto& e : expr) morphW[e.first] += e.second * (1 - s);
  for (auto& e : scream) morphW[e.first] += e.second * s;
  blinkT -= dt;
  if (blinkT < 0.12f && s < 0.5f) setMorph(frand() < 0.5f ? closeR : closeL, 0.7f);
  if (blinkT < 0) blinkT = 2 + frand() * 6;
  nodes[jaw].quat = quatEuler(-0.42f * s, jawEuler.y, jawEuler.z, "XYZ");
  // the wind-up key turns in clockwork ticks
  keyPhase += dt;
  float step = 0.55f;
  float tick = std::floor(keyPhase / step);
  float x = keyPhase - tick * step, frac = clampf(x / 0.09f, 0, 1);
  frac = frac * frac * (3 - 2 * frac);
  nodes[key].quat = quatEuler(keyEuler.x, keyEuler.y, (tick + frac) * 0.5f, "XYZ");
  // eye glow flickers like a failing bulb
  float fl = frand() < 0.03f ? 0.25f : 0.92f + frand() * 0.08f;
  for (auto& sp : sprites) sp.opacity = glow * fl * (0.8f + s * 0.4f);
  // hanging props swing from their anchor
  if (!hangers.empty()) computeWorld();
  M4 inv = hangers.empty() ? M4() : affineInverse(world[0]);
  for (auto& h : hangers) {
    V3 p = inv.point(nodeWorldPos(h.anchor));
    if (h.hasLast && dt > 0) {
      float vx = (p.x - h.last.x) / dt, vz = (p.z - h.last.z) / dt;
      h.vx += (-h.sx * 40 - vx * 6 - h.vx * 3) * dt;
      h.vy += (-h.sy * 40 - vz * 6 - h.vy * 3) * dt;
      h.sx += h.vx * dt; h.sy += h.vy * dt;
    }
    h.last = p; h.hasLast = true;
    nodes[h.obj].pos = p;
    nodes[h.obj].quat = h.level ? Quat() : quatEuler(h.sy * 0.6f, 0, -h.sx * 0.6f, "XYZ");
  }
  computeWorld();
}

// ======================================================================== spring bones (three-vrm VRMSpringBoneJoint)
void Character::springReset() {
  for (auto& j : springs) {
    if (!j.init) {
      j.initialRot = rest[j.bone].quat;
      j.initialLocal = M4::trs(rest[j.bone].pos, rest[j.bone].quat, rest[j.bone].scale);
      j.init = true;
    }
    nodes[j.bone].quat = j.initialRot;
  }
  computeWorld();
  for (auto& j : springs) {
    M4 toCenter = j.center >= 0 ? affineInverse(world[j.center]) : M4();
    j.currentTail = toCenter.point(world[j.bone].point(j.childPos));
    j.prevTail = j.currentTail;
  }
}

void Character::springUpdate(float dt) {
  if (dt <= 0 || springs.empty()) return;
  if (!springs[0].init) springReset();
  // the colliders sit on body bones that the springs don't move: place them once, not once per joint that checks them
  if (colOnSpring.size() != colliders.size()) {
    colOnSpring.assign(colliders.size(), 0);
    for (size_t ci = 0; ci < colliders.size(); ci++)
      for (const auto& sj : springs) if (sj.bone == colliders[ci].node) colOnSpring[ci] = 1;
    colPos.resize(colliders.size()); colSeg.resize(colliders.size());
  }
  auto placeCollider = [this](size_t ci) {
    const SpringCollider& co = colliders[ci];
    const M4& cw = world[co.node];
    colPos[ci] = cw.point(co.offset);
    V3 d = co.tail - co.offset;
    colSeg[ci] = V3(cw.m[0] * d.x + cw.m[4] * d.y + cw.m[8] * d.z, cw.m[1] * d.x + cw.m[5] * d.y + cw.m[9] * d.z,
                    cw.m[2] * d.x + cw.m[6] * d.y + cw.m[10] * d.z);
  };
  for (size_t ci = 0; ci < colliders.size(); ci++) if (!colOnSpring[ci]) placeCollider(ci);
  int cachedCenter = -2;  // most joints share a centre: its inverse once, not per joint
  M4 cachedWToCenter;
  for (auto& j : springs) {
    const CastNode& bn = nodes[j.bone];
    M4 parentW = bn.parent >= 0 ? world[bn.parent] : M4();
    world[j.bone] = affineMul(parentW, M4::trs(bn.pos, bn.quat, bn.scale));
    if (j.bone == cachedCenter) cachedCenter = -2;  // (a centre that moves with the springs)
    V3 head = nodeWorldPos(j.bone);
    V3 childW = world[j.bone].point(j.child >= 0 ? nodes[j.child].pos : j.childPos);
    j.boneLength = length(head - childW);
    M4 initW = affineMul(parentW, j.initialLocal);
    M4 initWInv = affineInverse(initW);
    V3 axisW = dirTransform(initW, j.axis);
    M4 centerToW = j.center >= 0 ? world[j.center] : M4();
    if (j.center >= 0 && j.center != cachedCenter) { cachedWToCenter = affineInverse(world[j.center]); cachedCenter = j.center; }
    const M4& wToCenter = j.center >= 0 ? cachedWToCenter : centerToW;
    V3 next = centerToW.point(j.currentTail + (j.currentTail - j.prevTail) * (1 - j.dragForce));
    next = next + axisW * (j.stiffness * dt) + j.gravityDir * (j.gravityPower * dt);
    next = head + normalize(next - head) * j.boneLength;
    for (int ci : j.colliders) {
      if (ci < 0 || ci >= (int)colliders.size()) continue;
      const SpringCollider& co = colliders[ci];
      if (colOnSpring[ci]) placeCollider(ci);
      const V3& cpos = colPos[ci];
      V3 dir;
      float dist;
      if (co.type == 1) {  // capsule
        const V3& seg = colSeg[ci];
        float l2 = dot(seg, seg);
        dir = next - cpos;
        float dd = dot(seg, dir);
        if (dd > 0) { if (l2 <= dd) dir = dir - seg; else dir = dir - seg * (dd / l2); }
      } else dir = next - cpos;
      float len = length(dir);
      dist = co.inside ? co.radius - j.hitRadius - len : len - j.hitRadius - co.radius;
      if (dist < 0 && len > 1e-6f) {
        dir = dir * (1.0f / len);
        if (co.inside) dir = dir * -1.0f;
        next = next + dir * (-dist);
        next = head + normalize(next - head) * j.boneLength;
      }
    }
    j.prevTail = j.currentTail;
    j.currentTail = wToCenter.point(next);
    V3 to = normalize(initWInv.point(next));
    nodes[j.bone].quat = quatMul(j.initialRot, quatFromUnitVectors(j.axis, to));
    world[j.bone] = affineMul(parentW, M4::trs(bn.pos, nodes[j.bone].quat, bn.scale));
    if (j.bone == cachedCenter) cachedCenter = -2;
  }
}
