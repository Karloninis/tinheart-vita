// The café as exported from the game (tools/export/pack.py writes assets/scene.tch): textures, materials, meshes
// (GPU buffers), entities (the static building in chunks, named parts, moving parts), lights, fog and the CCTV cams.
#pragma once
#include "gl.h"
#include "mathx.h"
#include <functional>
#include <string>
#include <vector>
#include <cstdint>

enum MatFlag : uint32_t {
  MF_UNLIT = 1, MF_AFFINE = 2, MF_TWO_SIDED = 4, MF_FOG = 8, MF_VCOLOR = 16, MF_TRANSPARENT = 32, MF_DEPTH_WRITE = 64,
  MF_DEPTH_TEST = 128, MF_DECAL = 256, MF_ADDITIVE = 512,
};
constexpr int VSTRIDE = 84;  // pos 3f, normal 3f, uv 2f, colour 4ub, light weights 12f

struct Texture { std::string name; int w = 0, h = 0; GLuint id = 0; };
struct Material {
  std::string name;
  uint32_t flags = 0;
  int side = 0;  // 0 front, 1 back, 2 both
  V3 color{1, 1, 1}, emissive{0, 0, 0};
  float opacity = 1, alphaTest = 0;
  int tex = -1;
};
struct Mesh { GLuint vbo = 0, ibo = 0; uint32_t nv = 0, ni = 0; V3 bmin, bmax; };
struct Draw { uint32_t mesh, mat; };
enum EntKind { ENT_STATIC = 0, ENT_KEPT = 1, ENT_MOVING = 2 };
struct Entity {
  std::string name;
  int kind = 0;
  bool visible = true;
  M4 parentWorld;  // moving parts: the frame they move in
  V3 pos, scale{1, 1, 1};
  Quat quat;
  std::vector<Draw> draws;
  M4 world;        // updated each frame (identity for baked parts)
  void update() { world = kind == ENT_MOVING ? parentWorld * M4::trs(pos, quat, scale) : M4(); }
};
struct Light { std::string name; int kind = 1, channel = -1; V3 color; float intensity = 0, distance = 0, decay = 2; V3 pos; };
struct CamDef { std::string name, room; V3 pos, look; };

struct Scene {
  std::vector<Texture> textures;
  std::vector<Material> materials;
  std::vector<Mesh> meshes;
  std::vector<Entity> entities;
  std::vector<Light> lights;
  std::vector<int> posters;
  std::vector<CamDef> cams;
  V3 fogColor;
  float fogNear = 3.5f, fogFar = 12;
  bool load(const std::vector<uint8_t>& data);
  // Merge the baked (static) parts that share a material and a region into one mesh each (opaque ones: transparent
  // parts keep their own draws, they're sorted back to front). data: the file load() read. region: a number per part
  // (its world box). Far fewer draw calls, the same picture. Returns the static draws left.
  int batchStatic(const std::vector<uint8_t>& data, const std::function<int(const V3&, const V3&)>& region);
  std::vector<std::pair<size_t, size_t>> meshSrc;  // where each mesh's vertices and indices sit in the file
  Entity* entity(const std::string& n);
  Material* material(const std::string& n);
  Light* light(const std::string& n);
  int texture(const std::string& n) const;
};
