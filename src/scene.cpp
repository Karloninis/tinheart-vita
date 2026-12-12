// Reads assets/scene.tch (written by tools/export/pack.py) and uploads it to the GPU.
#include "scene.h"
#include "platform.h"
#include <cstring>
#include <map>

namespace {
struct Reader {
  const uint8_t* p;
  const uint8_t* end;
  bool ok = true;
  template <class T> T get() {
    T v{};
    if (p + sizeof(T) > end) { ok = false; return v; }
    std::memcpy(&v, p, sizeof(T));
    p += sizeof(T);
    return v;
  }
  std::string str() {
    uint16_t n = get<uint16_t>();
    if (p + n > end) { ok = false; return {}; }
    std::string s((const char*)p, n);
    p += n;
    return s;
  }
  V3 v3() { V3 v; v.x = get<float>(); v.y = get<float>(); v.z = get<float>(); return v; }
  const uint8_t* take(size_t n) {
    if (p + n > end) { ok = false; return nullptr; }
    const uint8_t* q = p;
    p += n;
    return q;
  }
};
}  // namespace

bool Scene::load(const std::vector<uint8_t>& data) {
  if (data.size() < 8 || std::memcmp(data.data(), "TCH1", 4) != 0) { plat::log("scene: bad file (%d bytes)", (int)data.size()); return false; }
  Reader r{data.data() + 8, data.data() + data.size()};

  uint32_t nt = r.get<uint32_t>();
  for (uint32_t i = 0; i < nt && r.ok; i++) {
    Texture t;
    t.name = r.str();
    t.w = r.get<uint16_t>(); t.h = r.get<uint16_t>();
    uint8_t ws = r.get<uint8_t>(), wt = r.get<uint8_t>(), filt = r.get<uint8_t>();
    r.get<uint8_t>();  // format (0 = RGBA8)
    const uint8_t* px = r.take((size_t)t.w * t.h * 4);
    if (!px) break;
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t.w, t.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    GLint f = filt ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    auto wrap = [](uint8_t w) { return w == 0 ? GL_REPEAT : w == 2 ? GL_MIRRORED_REPEAT : GL_CLAMP_TO_EDGE; };
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap(ws));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap(wt));
    textures.push_back(t);
  }

  uint32_t nm = r.get<uint32_t>();
  for (uint32_t i = 0; i < nm && r.ok; i++) {
    Material m;
    m.name = r.str();
    m.flags = r.get<uint32_t>();
    m.side = r.get<uint8_t>();
    m.color = r.v3(); m.emissive = r.v3();
    m.opacity = r.get<float>(); m.alphaTest = r.get<float>();
    m.tex = r.get<int32_t>();
    materials.push_back(m);
  }

  uint32_t nmesh = r.get<uint32_t>();
  for (uint32_t i = 0; i < nmesh && r.ok; i++) {
    Mesh m;
    m.nv = r.get<uint32_t>(); m.ni = r.get<uint32_t>();
    m.bmin = r.v3(); m.bmax = r.v3();
    const uint8_t* vb = r.take((size_t)m.nv * VSTRIDE);
    const uint8_t* ib = r.take((size_t)m.ni * 2);
    if (m.ni % 2) r.take(2);
    if (!vb || !ib) break;
    meshSrc.push_back({(size_t)(vb - data.data()), (size_t)(ib - data.data())});
    glGenBuffers(1, &m.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)m.nv * VSTRIDE, vb, GL_STATIC_DRAW);
    glGenBuffers(1, &m.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)m.ni * 2, ib, GL_STATIC_DRAW);
    meshes.push_back(m);
  }

  uint32_t ne = r.get<uint32_t>();
  for (uint32_t i = 0; i < ne && r.ok; i++) {
    Entity e;
    e.name = r.str();
    e.kind = r.get<uint8_t>();
    e.visible = r.get<uint8_t>() != 0;
    for (int k = 0; k < 16; k++) e.parentWorld.m[k] = r.get<float>();
    e.pos = r.v3();
    e.quat.x = r.get<float>(); e.quat.y = r.get<float>(); e.quat.z = r.get<float>(); e.quat.w = r.get<float>();
    e.scale = r.v3();
    uint32_t nd = r.get<uint32_t>();
    for (uint32_t k = 0; k < nd; k++) { Draw d; d.mesh = r.get<uint32_t>(); d.mat = r.get<uint32_t>(); e.draws.push_back(d); }
    e.update();
    entities.push_back(e);
  }

  uint32_t nl = r.get<uint32_t>();
  for (uint32_t i = 0; i < nl && r.ok; i++) {
    Light l;
    l.name = r.str();
    l.kind = r.get<uint8_t>(); l.channel = r.get<int8_t>();
    l.color = r.v3();
    l.intensity = r.get<float>(); l.distance = r.get<float>(); l.decay = r.get<float>();
    l.pos = r.v3();
    lights.push_back(l);
  }
  fogColor = r.v3(); fogNear = r.get<float>(); fogFar = r.get<float>();
  uint32_t np = r.get<uint32_t>();
  for (uint32_t i = 0; i < np; i++) posters.push_back(r.get<int32_t>());
  uint32_t nc = r.get<uint32_t>();
  for (uint32_t i = 0; i < nc && r.ok; i++) {
    CamDef c;
    c.name = r.str(); c.room = r.str();
    c.pos = r.v3(); c.look = r.v3();
    cams.push_back(c);
  }
  plat::log("scene: %d textures, %d materials, %d meshes, %d entities, %d lights%s", (int)textures.size(), (int)materials.size(),
            (int)meshes.size(), (int)entities.size(), (int)lights.size(), r.ok ? "" : " (TRUNCATED)");
  return r.ok;
}

int Scene::batchStatic(const std::vector<uint8_t>& data, const std::function<int(const V3&, const V3&)>& region) {
  if (meshSrc.size() != meshes.size()) return -1;
  // meshes some other entity draws too stay as they are
  std::vector<int> users(meshes.size(), 0);
  for (const Entity& e : entities)
    if (e.kind != ENT_STATIC) for (const Draw& d : e.draws) if (d.mesh < users.size()) users[d.mesh]++;
  int before = 0, after = 0;
  for (Entity& e : entities) {
    if (e.kind != ENT_STATIC) continue;
    before += (int)e.draws.size();
    std::vector<Draw> keep;
    std::map<std::pair<uint32_t, int>, std::vector<uint32_t>> groups;  // (material, region) -> its parts, in file order
    std::vector<std::pair<uint32_t, int>> order;
    for (const Draw& d : e.draws) {
      const Material& m = materials[d.mat];
      if ((m.flags & MF_TRANSPARENT) || d.mesh >= meshes.size() || users[d.mesh]) { keep.push_back(d); continue; }
      std::pair<uint32_t, int> key(d.mat, region(meshes[d.mesh].bmin, meshes[d.mesh].bmax));  // baked parts: world = identity
      if (!groups.count(key)) order.push_back(key);
      groups[key].push_back(d.mesh);
    }
    for (const auto& key : order) {
      const std::vector<uint32_t>& parts = groups[key];
      if (parts.size() == 1) { keep.push_back(Draw{parts[0], key.first}); continue; }
      std::vector<uint8_t> vb;
      std::vector<uint16_t> ib;
      V3 lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
      auto flush = [&]() {
        if (ib.empty()) return;
        Mesh m;
        m.nv = (uint32_t)(vb.size() / VSTRIDE); m.ni = (uint32_t)ib.size();
        m.bmin = lo; m.bmax = hi;
        glGenBuffers(1, &m.vbo);
        glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vb.size(), vb.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &m.ibo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)ib.size() * 2, ib.data(), GL_STATIC_DRAW);
        meshes.push_back(m);
        keep.push_back(Draw{(uint32_t)meshes.size() - 1, key.first});
        vb.clear(); ib.clear();
        lo = V3(1e9f, 1e9f, 1e9f); hi = V3(-1e9f, -1e9f, -1e9f);
      };
      for (uint32_t mi : parts) {
        const uint32_t nv = meshes[mi].nv, ni = meshes[mi].ni;  // (copies: flush() can move the meshes)
        const V3 bmn = meshes[mi].bmin, bmx = meshes[mi].bmax;
        if (vb.size() / VSTRIDE + nv > 65535) flush();
        uint32_t base = (uint32_t)(vb.size() / VSTRIDE);
        const uint8_t* sv = data.data() + meshSrc[mi].first;
        vb.insert(vb.end(), sv, sv + (size_t)nv * VSTRIDE);
        const uint8_t* si = data.data() + meshSrc[mi].second;
        for (uint32_t k = 0; k < ni; k++) {
          uint16_t v;
          std::memcpy(&v, si + k * 2, 2);
          ib.push_back((uint16_t)(v + base));
        }
        lo = V3(std::min(lo.x, bmn.x), std::min(lo.y, bmn.y), std::min(lo.z, bmn.z));
        hi = V3(std::max(hi.x, bmx.x), std::max(hi.y, bmx.y), std::max(hi.z, bmx.z));
      }
      flush();
    }
    e.draws = keep;
    after += (int)e.draws.size();
  }
  // the parts that went into a batch and nothing draws on its own any more: free their buffers
  std::vector<char> used(meshes.size(), 0);
  for (const Entity& e : entities) for (const Draw& d : e.draws) if (d.mesh < used.size()) used[d.mesh] = 1;
  for (size_t i = 0; i < meshSrc.size(); i++)
    if (!used[i] && meshes[i].vbo) { glDeleteBuffers(1, &meshes[i].vbo); glDeleteBuffers(1, &meshes[i].ibo); meshes[i].vbo = meshes[i].ibo = 0; }
  plat::log("scene: baked parts batched, %d draws -> %d", before, after);
  return after;
}

Entity* Scene::entity(const std::string& n) { for (auto& e : entities) if (e.name == n) return &e; return nullptr; }
Material* Scene::material(const std::string& n) { for (auto& m : materials) if (m.name == n) return &m; return nullptr; }
Light* Scene::light(const std::string& n) { for (auto& l : lights) if (l.name == n) return &l; return nullptr; }
int Scene::texture(const std::string& n) const { for (size_t i = 0; i < textures.size(); i++) if (textures[i].name == n) return (int)i; return -1; }
