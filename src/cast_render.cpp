// Draws the animatronics: GPU skinning (4 joints per vertex, up to 32 joint matrices per draw as 3x4 rows),
// MToon's toon lighting per vertex (shade colour <-> lit colour across linearstep(-1+toony, 1-toony, N.L+shift)
// for each light, plus ambient on the lit colour) with the PSX vertex snap and fog; PSX parts get Gouraud Lambert.
// Then the eye glows: additive camera-facing sprites.
#include "cast.h"
#include "platform.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
const char* VS = R"(
attribute vec3 aPos;
attribute vec3 aNrm;
attribute vec2 aUv;
attribute vec4 aJ;
attribute vec4 aW;
uniform vec4 uBones[96];
uniform mat4 uVP;
uniform mat4 uV;
uniform vec4 uLP0;
uniform vec4 uLP1;
uniform vec4 uLP2;
uniform vec4 uLP3;
uniform vec3 uLC0;
uniform vec3 uLC1;
uniform vec3 uLC2;
uniform vec3 uLC3;
uniform vec3 uAmbient;
uniform vec3 uToon;
uniform vec2 uSnap;
uniform vec2 uFog;
varying vec3 vA;
varying vec3 vB;
varying vec2 vUv;
varying float vFog;
varying vec4 vScr;
vec2 shade(vec3 P, vec3 N, vec4 lp) {
  vec3 lv = lp.xyz - P;
  float d = length(lv);
  float nl = clamp(dot(N, lv / max(d, 0.0001)), -1.0, 1.0);
  float lo = -1.0 + uToon.y;
  float hi = 1.0 - uToon.y;
  float sm = clamp((nl + uToon.x - lo) / max(hi - lo, 0.0001), 0.0, 1.0);
  float sl = mix(sm, max(nl, 0.0), uToon.z);
  float r = d / lp.w;
  float c = clamp(1.0 - r * r * r * r, 0.0, 1.0);
  return vec2(sl, c * c / max(d * d, 0.01));
}
void main() {
  vec4 p = vec4(aPos, 1.0);
  vec4 n = vec4(aNrm, 0.0);
  // floor() before int(): the Vita's compiler (fastint) rounds int() to the nearest even number, so int(j + 0.5) gave
  // every odd joint its neighbour's matrix (1.0's exploding maids)
  int i0 = int(floor(aJ.x + 0.5)) * 3;
  int i1 = int(floor(aJ.y + 0.5)) * 3;
  int i2 = int(floor(aJ.z + 0.5)) * 3;
  int i3 = int(floor(aJ.w + 0.5)) * 3;
  // blend the four joints' rows by weight, then bend once (the same sum as bending by each joint and blending, with
  // about half the work)
  vec4 r0 = uBones[i0] * aW.x + uBones[i1] * aW.y + uBones[i2] * aW.z + uBones[i3] * aW.w;
  vec4 r1 = uBones[i0 + 1] * aW.x + uBones[i1 + 1] * aW.y + uBones[i2 + 1] * aW.z + uBones[i3 + 1] * aW.w;
  vec4 r2 = uBones[i0 + 2] * aW.x + uBones[i1 + 2] * aW.y + uBones[i2 + 2] * aW.z + uBones[i3 + 2] * aW.w;
  vec3 P = vec3(dot(r0, p), dot(r1, p), dot(r2, p));
  vec3 N = normalize(vec3(dot(r0, n), dot(r1, n), dot(r2, n)));
  vec2 s0 = shade(P, N, uLP0);
  vec2 s1 = shade(P, N, uLP1);
  vec2 s2 = shade(P, N, uLP2);
  vec2 s3 = shade(P, N, uLP3);
  vec3 l0 = uLC0 * s0.y;
  vec3 l1 = uLC1 * s1.y;
  vec3 l2 = uLC2 * s2.y;
  vec3 l3 = uLC3 * s3.y;
  vA = l0 * (1.0 - s0.x) + l1 * (1.0 - s1.x) + l2 * (1.0 - s2.x) + l3 * (1.0 - s3.x);
  vB = uAmbient + l0 * s0.x + l1 * s1.x + l2 * s2.x + l3 * s3.x;
  vec4 clip = uVP * vec4(P, 1.0);
  vec4 mv = uV * vec4(P, 1.0);
  if (uSnap.x > 0.0 && clip.w > 0.0) {
    vec2 g = uSnap * 0.5;
    clip.xy = floor(clip.xy / clip.w * g + 0.5) / g * clip.w;
  }
  gl_Position = clip;
  vScr = clip;
  vUv = aUv;
  vFog = smoothstep(uFog.x, uFog.y, -mv.z);
}
)";
const char* FS = R"(
uniform sampler2D uTex;
uniform sampler2D uEmisTex;
uniform vec3 uLit;
uniform vec3 uShade;
uniform vec3 uEmis;
uniform float uEmisMap;
uniform float uOpacity;
uniform float uCutoff;
uniform vec3 uFogColor;
uniform float uFogOn;
uniform vec4 uGhost;
uniform vec2 uRes;
varying vec3 vA;
varying vec3 vB;
varying vec2 vUv;
varying float vFog;
varying vec4 vScr;
vec3 toLinear(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4, 2.4, 2.4)), step(vec3(0.04045, 0.04045, 0.04045), c)); }
vec3 toSRGB(vec3 c) {
  c = clamp(c, 0.0, 1.0);
  return mix(c * 12.92, 1.055 * pow(c, vec3(0.41666667, 0.41666667, 0.41666667)) - 0.055, step(vec3(0.0031308, 0.0031308, 0.0031308), c));
}
void main() {
  if (uGhost.x < 1.0) {
    // Walter's stipple (ghost.ts): drop a share of the pixels in a 4x4 ordered pattern, by the pixel's place in the
    // target (from the clip position: the Vita's GLSL has no gl_FragCoord), the pattern shifted to make it crawl
    vec2 px = floor((vScr.xy / vScr.w * 0.5 + 0.5) * uRes + uGhost.yz);
    vec2 lo = px - 2.0 * floor(px * 0.5);
    vec2 hi = floor(px * 0.5);
    hi = hi - 2.0 * floor(hi * 0.5);
    float bay = 4.0 * (2.0 * lo.x + 3.0 * lo.y - 4.0 * lo.x * lo.y) + (2.0 * hi.x + 3.0 * hi.y - 4.0 * hi.x * hi.y);
    if ((bay + 0.5) / 16.0 > uGhost.x) discard;
  }
  vec4 tx = texture2D(uTex, vUv);
  vec3 tc = toLinear(tx.rgb);
  float a = tx.a * uOpacity;
  if (a < uCutoff) discard;
  vec3 em = mix(vec3(1.0, 1.0, 1.0), tc, uEmisMap);
  if (uEmisMap > 1.5) em = toLinear(texture2D(uEmisTex, vUv).rgb);  // an emission map of its own
  vec3 col = tc * (uShade * vA + uLit * vB) * 0.31830989 + uEmis * em;
  col = mix(col, uFogColor, vFog * uFogOn);
  gl_FragColor = vec4(toSRGB(col), a);
}
)";
const char* SVS = R"(
attribute vec3 aPos;
attribute vec2 aUv;
uniform mat4 uVP;
varying vec2 vUv;
void main() { vUv = aUv; gl_Position = uVP * vec4(aPos, 1.0); }
)";
const char* SFS = R"(
uniform sampler2D uTex;
uniform vec4 uCol;
varying vec2 vUv;
void main() { vec4 tx = texture2D(uTex, vUv); gl_FragColor = vec4(tx.rgb * uCol.rgb * uCol.a * tx.a, 1.0); }
)";
#ifdef __vita__
const char* PREFIX = "";
#else
const char* PREFIX = "precision highp float;\n";
#endif
GLuint sh(GLenum t, const char* src) {
  GLuint s = glCreateShader(t);
  std::string full = (t == GL_FRAGMENT_SHADER ? std::string(PREFIX) : std::string()) + src;
  const char* p = full.c_str();
  glShaderSource(s, 1, &p, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) { char log[2048] = {0}; glGetShaderInfoLog(s, sizeof log, nullptr, log); plat::log("cast shader: %s", log); }
  return s;
}
GLuint prog(const char* vs, const char* fs) {
  GLuint p = glCreateProgram();
  glAttachShader(p, sh(GL_VERTEX_SHADER, vs));
  glAttachShader(p, sh(GL_FRAGMENT_SHADER, fs));
  glLinkProgram(p);
  GLint ok = 0;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) { char log[2048] = {0}; glGetProgramInfoLog(p, sizeof log, nullptr, log); plat::log("cast program: %s", log); }
  return p;
}
}  // namespace

bool CastRenderer::init() {
#ifndef __vita__
  if (const char* e = getenv("TINHEART_LOD")) lodMode = atoi(e);
#endif
  p.id = prog(VS, FS);
  GLuint id = p.id;
  p.aPos = glGetAttribLocation(id, "aPos"); p.aNrm = glGetAttribLocation(id, "aNrm"); p.aUv = glGetAttribLocation(id, "aUv");
  p.aJ = glGetAttribLocation(id, "aJ"); p.aW = glGetAttribLocation(id, "aW");
  p.uBones = glGetUniformLocation(id, "uBones");
  if (p.uBones < 0) p.uBones = glGetUniformLocation(id, "uBones[0]");
  p.uVP = glGetUniformLocation(id, "uVP"); p.uV = glGetUniformLocation(id, "uV");
  for (int i = 0; i < 4; i++) {
    char n[8];
    snprintf(n, sizeof n, "uLP%d", i); p.uLP[i] = glGetUniformLocation(id, n);
    snprintf(n, sizeof n, "uLC%d", i); p.uLC[i] = glGetUniformLocation(id, n);
  }
  p.uAmbient = glGetUniformLocation(id, "uAmbient"); p.uLit = glGetUniformLocation(id, "uLit"); p.uShade = glGetUniformLocation(id, "uShade");
  p.uToon = glGetUniformLocation(id, "uToon"); p.uSnap = glGetUniformLocation(id, "uSnap"); p.uFog = glGetUniformLocation(id, "uFog");
  p.uFogColor = glGetUniformLocation(id, "uFogColor"); p.uFogOn = glGetUniformLocation(id, "uFogOn"); p.uTex = glGetUniformLocation(id, "uTex");
  p.uEmis = glGetUniformLocation(id, "uEmis"); p.uEmisMap = glGetUniformLocation(id, "uEmisMap"); p.uEmisTex = glGetUniformLocation(id, "uEmisTex"); p.uOpacity = glGetUniformLocation(id, "uOpacity");
  p.uCutoff = glGetUniformLocation(id, "uCutoff");
  p.uGhost = glGetUniformLocation(id, "uGhost"); p.uRes = glGetUniformLocation(id, "uRes");
  sprProg = prog(SVS, SFS);
  sPos = glGetAttribLocation(sprProg, "aPos"); sUv = glGetAttribLocation(sprProg, "aUv");
  sTex = glGetUniformLocation(sprProg, "uTex"); sCol = glGetUniformLocation(sprProg, "uCol");
  glGenBuffers(1, &sprVbo);
  const uint8_t w[4] = {255, 255, 255, 255};
  glGenTextures(1, &whiteTex);
  glBindTexture(GL_TEXTURE_2D, whiteTex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, w);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  return p.aPos >= 0 && p.uBones >= 0;
}

void CastRenderer::draw(Cast& cast, const Scene& scene, const M4& view, const M4& proj, const V3& camPos, const V3&, const V3&,
                        float snapX, float snapY, bool transparentPass) {
  M4 vp = proj * view;
  V3 ambient;
  std::vector<const Light*> points;
  for (const Light& l : scene.lights) {
    if (l.kind == 0) ambient = ambient + l.color * l.intensity;
    if (l.kind == 1 && l.intensity > 0) points.push_back(&l);
  }
  bool bound = false;
  const Character* cur = nullptr;
  std::vector<float> rows(CAST_JMAX * 12);
  int n = 0;
  for (Character& c : cast.chars) {
    if (!c.visible) continue;
    // rough cull: a box around her feet (her root as it is now: off screen her world matrices can be a few frames old)
    V3 r = c.nodes[0].pos;
    {
      int out[6] = {0, 0, 0, 0, 0, 0};
      for (int i = 0; i < 8; i++) {
        V3 q(r.x + ((i & 1) ? 1.2f : -1.2f), r.y + ((i & 2) ? 2.4f : -0.3f), r.z + ((i & 4) ? 1.2f : -1.2f));
        float x = vp.m[0] * q.x + vp.m[4] * q.y + vp.m[8] * q.z + vp.m[12], y = vp.m[1] * q.x + vp.m[5] * q.y + vp.m[9] * q.z + vp.m[13];
        float z = vp.m[2] * q.x + vp.m[6] * q.y + vp.m[10] * q.z + vp.m[14], w = vp.m[3] * q.x + vp.m[7] * q.y + vp.m[11] * q.z + vp.m[15];
        out[0] += x < -w; out[1] += x > w; out[2] += y < -w; out[3] += y > w; out[4] += z < -w; out[5] += z > w;
      }
      bool culled = false;
      for (int k = 0; k < 6; k++) if (out[k] == 8) culled = true;
      if (culled) continue;
      if (canSee && !canSee(V3(r.x - 1.2f, r.y - 0.3f, r.z - 1.2f), V3(r.x + 1.2f, r.y + 2.4f, r.z + 1.2f))) continue;
    }
    if (c.lagDt > 0 && !c.onScreen) { c.update(std::min(c.lagDt, 0.1f)); c.lagDt = 0; }  // a new view found her
    // small on screen (her height under LOD_PX pixels of the target): the coarse copies of her parts
    int lodLevel = -1;
    {
      V3 mid = r + V3(0, 0.9f, 0);
      float depth = -(view.m[2] * mid.x + view.m[6] * mid.y + view.m[10] * mid.z + view.m[14]);
      float px = depth > 0.05f ? 1.8f * proj.m[5] / depth * resH * 0.5f : 1e9f;
      if (lodMode == 1) lodLevel = px < LOD_PX[1] ? 1 : px < LOD_PX[0] ? 0 : -1;
      else if (lodMode >= 2) lodLevel = lodMode - 2;
    }
    // the four strongest lights at her head
    V3 h = r + V3(0, 1.3f, 0);
    std::vector<std::pair<float, const Light*>> best;
    for (const Light* l : points) {
      if (l->intensity <= 0) continue;  // off: it would add nothing
      float d = length(l->pos - h);
      if (l->distance > 0 && d > l->distance + 1.0f) continue;
      best.push_back({l->intensity / (1.0f + d * d), l});
    }
    std::sort(best.begin(), best.end(), [](auto& a, auto& b) { return a.first > b.first; });
    // skin matrices for every joint
    std::vector<M4> skin(c.joints.size());
    for (size_t j = 0; j < c.joints.size(); j++) skin[j] = c.world[c.joints[j].first] * c.joints[j].second;
    for (CastDraw& d : c.draws) {
      const CastMaterial& m = c.mats[d.mat];
      bool tr = (m.flags & 2) != 0;
      if (tr != transparentPass) continue;
      if (!bound) {
        bound = true;
        glUseProgram(p.id);
        glUniformMatrix4fv(p.uVP, 1, GL_FALSE, vp.m);
        glUniformMatrix4fv(p.uV, 1, GL_FALSE, view.m);
        glUniform2f(p.uSnap, snapX, snapY);
        glUniform2f(p.uFog, scene.fogNear, scene.fogFar);
        glUniform3f(p.uFogColor, scene.fogColor.x, scene.fogColor.y, scene.fogColor.z);
        glUniform1i(p.uTex, 0);
        glUniform1i(p.uEmisTex, 1);
        glUniform2f(p.uRes, resW, resH);
        glEnable(GL_DEPTH_TEST);
      }
      if (cur != &c) {  // her ghosting and her lights, once for all her parts
        cur = &c;
        glUniform4f(p.uGhost, c.ghostCover, c.ghostShiftX, c.ghostShiftY, 0);
        glUniform3f(p.uAmbient, ambient.x, ambient.y, ambient.z);
        for (int i = 0; i < 4; i++) {
          if (i < (int)best.size()) {
            const Light* l = best[i].second;
            glUniform4f(p.uLP[i], l->pos.x, l->pos.y, l->pos.z, l->distance > 0 ? l->distance : 1000.0f);
            glUniform3f(p.uLC[i], l->color.x * l->intensity, l->color.y * l->intensity, l->color.z * l->intensity);
          } else { glUniform4f(p.uLP[i], 0, -1000, 0, 1); glUniform3f(p.uLC[i], 0, 0, 0); }
        }
      }
      // morphing faces: blend on the CPU when the weights changed
      if (!d.morphs.empty()) {
        bool changed = d.lastW.size() != d.morphs.size();
        if (changed) d.lastW.assign(d.morphs.size(), -1);
        for (size_t k = 0; k < d.morphs.size(); k++) if (std::fabs(d.lastW[k] - c.morphW[d.morphs[k].first]) > 1e-4f) changed = true;
        if (changed) {
          std::vector<uint8_t> v = d.verts;
          for (uint32_t i = 0; i < d.nv; i++) {
            float* pp = (float*)&v[i * CAST_VSTRIDE];
            for (size_t k = 0; k < d.morphs.size(); k++) {
              float w = c.morphW[d.morphs[k].first];
              if (w == 0) continue;
              const float* dl = &d.morphs[k].second[i * 3];
              pp[0] += dl[0] * w; pp[1] += dl[1] * w; pp[2] += dl[2] * w;
            }
          }
          for (size_t k = 0; k < d.morphs.size(); k++) d.lastW[k] = c.morphW[d.morphs[k].first];
          glBindBuffer(GL_ARRAY_BUFFER, d.vbo);
          glBufferData(GL_ARRAY_BUFFER, v.size(), v.data(), GL_DYNAMIC_DRAW);
        }
      }
      for (size_t j = 0; j < d.joints.size() && j < (size_t)CAST_JMAX; j++) {
        const M4& S = skin[d.joints[j]];
        for (int rr = 0; rr < 3; rr++) for (int cc = 0; cc < 4; cc++) rows[j * 12 + rr * 4 + cc] = S(rr, cc);
      }
      glUniform4fv(p.uBones, (GLsizei)(std::min(d.joints.size(), (size_t)CAST_JMAX) * 3), rows.data());
      bool psx = m.kind == 1, unlit = (m.flags & 1) != 0;
      glUniform3f(p.uToon, m.shift, m.toony, psx ? 1.0f : 0.0f);
      if (unlit) {  // PSX unlit parts: colour as is
        glUniform3f(p.uLit, 0, 0, 0); glUniform3f(p.uShade, 0, 0, 0);
        glUniform3f(p.uEmis, m.color.x + m.emissive.x, m.color.y + m.emissive.y, m.color.z + m.emissive.z);
        glUniform1f(p.uEmisMap, 1);
      } else {
        glUniform3f(p.uLit, m.color.x, m.color.y, m.color.z);
        if (psx) glUniform3f(p.uShade, 0, 0, 0); else glUniform3f(p.uShade, m.shade.x, m.shade.y, m.shade.z);
        float ei = psx ? 1 : m.emissiveIntensity;
        glUniform3f(p.uEmis, m.emissive.x * ei, m.emissive.y * ei, m.emissive.z * ei);
        bool own = m.emisTex >= 0 && m.emisTex < (int)cast.textures.size() && (m.emissive.x > 0 || m.emissive.y > 0 || m.emissive.z > 0);
        glUniform1f(p.uEmisMap, own ? 2.0f : (m.flags & 32) ? 1.0f : 0.0f);
        if (own) { glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, cast.textures[m.emisTex].id); }
      }
      glUniform1f(p.uOpacity, m.opacity);
      glUniform1f(p.uCutoff, m.cutoff > 0 ? m.cutoff : -1.0f);
      glUniform1f(p.uFogOn, (m.flags & 8) ? 1.0f : 0.0f);
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, m.tex >= 0 && m.tex < (int)cast.textures.size() ? cast.textures[m.tex].id : whiteTex);
      if (m.side == 2) glDisable(GL_CULL_FACE);
      else { glEnable(GL_CULL_FACE); glCullFace(m.side == 1 ? GL_FRONT : GL_BACK); }
      glDepthMask((m.flags & 4) ? GL_TRUE : GL_FALSE);
      if (tr) { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); } else glDisable(GL_BLEND);
      const CastDraw::Lod* coarse = lodLevel >= 0 && d.lod[lodLevel].ibo ? &d.lod[lodLevel] : lodLevel == 1 && d.lod[0].ibo ? &d.lod[0] : nullptr;
      glBindBuffer(GL_ARRAY_BUFFER, coarse ? coarse->vbo : d.vbo);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, coarse ? coarse->ibo : d.ibo);
      auto attr = [](GLint loc, int k, GLenum type, bool norm, int off) {
        if (loc < 0) return;
        glEnableVertexAttribArray(loc);
        glVertexAttribPointer(loc, k, type, norm ? GL_TRUE : GL_FALSE, CAST_VSTRIDE, (const void*)(intptr_t)off);
      };
      attr(p.aPos, 3, GL_FLOAT, false, 0);
      attr(p.aNrm, 3, GL_FLOAT, false, 12);
      attr(p.aUv, 2, GL_FLOAT, false, 24);
      attr(p.aJ, 4, GL_UNSIGNED_BYTE, false, 32);
      attr(p.aW, 4, GL_UNSIGNED_BYTE, true, 36);
      glDrawElements(GL_TRIANGLES, coarse ? coarse->ni : d.ni, GL_UNSIGNED_SHORT, nullptr);
      n++;
    }
  }
  if (bound) {
    for (int a = 0; a < 8; a++) glDisableVertexAttribArray(a);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
  }
  drawsLastFrame = n;
  (void)camPos;
}

void CastRenderer::drawSprites(Cast& cast, const M4& view, const M4& proj, const V3& right, const V3& up) {
  M4 vp = proj * view;
  bool bound = false;
  for (Character& c : cast.chars) {
    if (!c.visible) continue;
    for (auto& s : c.sprites) {
      const CastMaterial& m = c.mats[s.mat];
      if (!c.nodes[s.node].visible) continue;
      // the sprite's world scale (its node is scaled; parents are unscaled VRM bones)
      V3 ctr = c.nodeWorldPos(s.node);
      const M4& w = c.world[s.node];
      float size = std::sqrt(w.m[0] * w.m[0] + w.m[1] * w.m[1] + w.m[2] * w.m[2]);
      V3 rx = right * (size * 0.5f), uy = up * (size * 0.5f);
      V3 q[4] = {ctr - rx - uy, ctr + rx - uy, ctr - rx + uy, ctr + rx + uy};
      float vb[20] = {q[0].x, q[0].y, q[0].z, 0, 0, q[1].x, q[1].y, q[1].z, 1, 0, q[2].x, q[2].y, q[2].z, 0, 1, q[3].x, q[3].y, q[3].z, 1, 1};
      if (!bound) {
        bound = true;
        glUseProgram(sprProg);
        glUniformMatrix4fv(glGetUniformLocation(sprProg, "uVP"), 1, GL_FALSE, vp.m);
        glUniform1i(sTex, 0);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDepthMask(GL_FALSE);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
      }
      glUniform4f(sCol, m.color.x, m.color.y, m.color.z, s.opacity);
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, m.tex >= 0 && m.tex < (int)cast.textures.size() ? cast.textures[m.tex].id : whiteTex);
      glBindBuffer(GL_ARRAY_BUFFER, sprVbo);
      glBufferData(GL_ARRAY_BUFFER, sizeof vb, vb, GL_DYNAMIC_DRAW);
      glEnableVertexAttribArray(sPos);
      glVertexAttribPointer(sPos, 3, GL_FLOAT, GL_FALSE, 20, (const void*)0);
      glEnableVertexAttribArray(sUv);
      glVertexAttribPointer(sUv, 2, GL_FLOAT, GL_FALSE, 20, (const void*)12);
      glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
  }
  if (bound) {
    glDisableVertexAttribArray(sPos); glDisableVertexAttribArray(sUv);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
  }
}
