#include "render.h"
#include "platform.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
// GLSL ES 1.00, kept to what vitaGL's GLSL->CG translator handles: no arrays, no matrix indexing, no gl_FragCoord,
// vector constructors always with every component, and no variables called s / t (its header #defines them).
const char* VS_COMMON = R"(
attribute vec3 aPos;
attribute vec3 aNrm;
attribute vec2 aUv;
attribute vec4 aCol;
attribute vec4 aWa;
attribute vec4 aWb;
attribute vec4 aWc;
uniform mat4 uMvp;
uniform mat4 uMv;
uniform vec3 uAmbient;
uniform vec2 uSnap;
uniform vec2 uFog;
uniform float uLit;
uniform float uDepthBias;
varying vec3 vLight;
varying vec4 vCol;
varying vec2 vUv;
varying vec3 vUvA;
varying float vFog;
)";

// static building: lighting baked per light (pack.py), lit by the lights' current colours x intensities
const char* VS_BAKED = R"(
uniform vec3 uCh0;
uniform vec3 uCh1;
uniform vec3 uCh2;
uniform vec3 uCh3;
uniform vec3 uCh4;
uniform vec3 uCh5;
uniform vec3 uCh6;
uniform vec3 uCh7;
uniform vec3 uCh8;
uniform float uSteady;
vec3 lighting() {
  return uAmbient + uCh0 * aWa.x + uCh1 * aWa.y + uCh2 * aWa.z + uCh3 * aWa.w + uCh4 * aWb.x + uCh5 * aWb.y
       + uCh6 * aWb.z + uCh7 * aWb.w + uCh8 * aWc.x + aWc.yzw * uSteady;
}
)";

// moving parts: the four strongest nearby point lights, computed live (same maths as PsxMaterial)
const char* VS_LIVE = R"(
uniform mat4 uModel;
uniform vec4 uLP0;
uniform vec4 uLP1;
uniform vec4 uLP2;
uniform vec4 uLP3;
uniform vec3 uLC0;
uniform vec3 uLC1;
uniform vec3 uLC2;
uniform vec3 uLC3;
uniform float uTwo;
float term(vec3 P, vec3 N, vec4 lp) {
  vec3 lv = lp.xyz - P;
  float d = length(lv);
  float nl = dot(N, lv / max(d, 0.0001));
  nl = mix(max(nl, 0.0), abs(nl), uTwo);
  float r = d / lp.w;
  float c = clamp(1.0 - r * r * r * r, 0.0, 1.0);
  return nl * c * c / max(d * d, 0.01);
}
vec3 lighting() {
  vec3 P = (uModel * vec4(aPos, 1.0)).xyz;
  vec3 N = normalize((uModel * vec4(aNrm, 0.0)).xyz);
  return uAmbient + uLC0 * term(P, N, uLP0) + uLC1 * term(P, N, uLP1) + uLC2 * term(P, N, uLP2) + uLC3 * term(P, N, uLP3);
}
)";

const char* VS_MAIN = R"(
void main() {
  vec4 p = uMvp * vec4(aPos, 1.0);
  vec4 mv = uMv * vec4(aPos, 1.0);
  vLight = mix(vec3(3.14159265, 3.14159265, 3.14159265), lighting(), uLit);
  vCol = aCol;
  if (uSnap.x > 0.0 && p.w > 0.0) {
    vec2 g = uSnap * 0.5;
    p.xy = floor(p.xy / p.w * g + 0.5) / g * p.w;
  }
  // decals (posters, screens, signs) win the depth test against the wall they sit on, like the game's polygonOffset,
  // but in the shader so it doesn't depend on how the GPU scales depth bias
  p.z -= uDepthBias * p.w;
  gl_Position = p;
  vUv = aUv;
  vUvA = vec3(aUv * p.w, p.w);
  vFog = smoothstep(uFog.x, uFog.y, -mv.z);
}
)";

const char* FS_SCENE = R"(
uniform sampler2D uTex;
uniform vec4 uColor;
uniform vec3 uEmissive;
uniform float uAffine;
uniform float uAlphaTest;
uniform vec3 uFogColor;
uniform float uFogOn;
varying vec3 vLight;
varying vec4 vCol;
varying vec2 vUv;
varying vec3 vUvA;
varying float vFog;
vec3 toLinear(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4, 2.4, 2.4)), step(vec3(0.04045, 0.04045, 0.04045), c)); }
vec3 toSRGB(vec3 c) {
  c = clamp(c, 0.0, 1.0);
  return mix(c * 12.92, 1.055 * pow(c, vec3(0.41666667, 0.41666667, 0.41666667)) - 0.055, step(vec3(0.0031308, 0.0031308, 0.0031308), c));
}
void main() {
  vec2 uv = mix(vUv, vUvA.xy / vUvA.z, uAffine);
  vec4 tx = texture2D(uTex, uv);
  vec4 c = uColor * vec4(toLinear(tx.rgb), tx.a) * vCol;
  if (c.a < uAlphaTest) discard;
  vec3 col = c.rgb * vLight * 0.31830989 + uEmissive;
  col = mix(col, uFogColor, vFog * uFogOn);
  gl_FragColor = vec4(toSRGB(col), c.a);
}
)";

const char* VS_POST = R"(
attribute vec2 aPos;
varying vec2 vUv;
void main() { vUv = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.0, 1.0); }
)";

// pipeline.ts POST_FRAG, with the PS1 15-bit colour + 4x4 ordered dither (psx.ts psxQuantize) done here per low-res pixel
const char* FS_POST = R"(
uniform sampler2D tScene;
uniform vec2 uLow;
uniform vec2 uOut;
uniform float uTime;
uniform float uVignette;
uniform float uGrain;
uniform float uScan;
uniform float uStatic;
uniform float uRoll;
uniform float uChroma;
uniform float uJitter;
uniform float uWarp;
uniform float uFade;
uniform float uFlash;
uniform float uLevels;
uniform float uDither;
uniform vec3 uTint;
uniform vec3 uFlashColor;
varying vec2 vUv;
float hash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float bayer(vec2 p) {
  vec2 a = mod(p, 2.0);
  vec2 b = mod(floor(p * 0.5), 2.0);
  return 4.0 * mod(2.0 * a.x + 3.0 * a.y, 4.0) + mod(2.0 * b.x + 3.0 * b.y, 4.0);
}
void main() {
  vec2 uv = vUv;
  vec2 cw = uv - 0.5;
  uv = 0.5 + cw * (1.0 + uWarp * 0.12 * dot(cw, cw) * 4.0);
  vec2 px = uv * uOut;
  float scanY = floor(px.y);
  float j = hash(vec2(scanY * 0.37, floor(uTime * 24.0)));
  uv.x += step(0.93, j) * (j - 0.965) * 30.0 * uJitter / uOut.x;
  float o = uChroma / uOut.x;
  vec3 col = vec3(texture2D(tScene, uv + vec2(o, 0.0)).r, texture2D(tScene, uv).g, texture2D(tScene, uv - vec2(o, 0.0)).b);
  col += (bayer(floor(uv * uLow)) / 16.0 - 0.5) * uDither / uLevels;
  col = floor(clamp(col, 0.0, 1.0) * (uLevels - 1.0) + 0.5) / (uLevels - 1.0);
  col *= uTint;
  float tf = floor(uTime * 30.0);
  float n = hash(vec2(floor(px.x * 0.5), floor(px.y * 0.5)) + tf * 1.731);
  float sv = hash(vec2(floor(px.x * 0.5) + tf * 3.1, floor(px.y * 0.5) * 1.3 - tf)) * 0.9 + 0.05;
  col = mix(col, vec3(sv, sv, sv), uStatic);
  float bar = fract(uv.y * 0.6 - uTime * 0.22);
  col *= 1.0 - uRoll * 0.35 * smoothstep(0.0, 0.08, bar) * smoothstep(0.22, 0.08, bar);
  col += uRoll * 0.05 * smoothstep(0.1, 0.0, abs(bar - 0.04));
  col += (n - 0.5) * uGrain;
  vec2 v = vUv - 0.5;
  col *= 1.0 - uVignette * smoothstep(0.18, 0.75, dot(v, v) * 2.2);
  float outside = step(0.5, uWarp) * max(max(step(uv.x, 0.0), step(1.0, uv.x)), max(step(uv.y, 0.0), step(1.0, uv.y)));
  col *= 1.0 - outside;
  gl_FragColor = vec4(col, 1.0);
}
)";

// FS_POST with the feed effects (warp, jitter, chroma split, static, rolling bar) taken out: what it gives when they're
// all 0, for less work per pixel (the office view)
const char* FS_POST_LITE = R"(
uniform sampler2D tScene;
uniform vec2 uLow;
uniform vec2 uOut;
uniform float uTime;
uniform float uVignette;
uniform float uGrain;
uniform float uFade;
uniform float uFlash;
uniform float uLevels;
uniform float uDither;
uniform vec3 uTint;
uniform vec3 uFlashColor;
varying vec2 vUv;
float hash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float bayer(vec2 p) {
  vec2 a = mod(p, 2.0);
  vec2 b = mod(floor(p * 0.5), 2.0);
  return 4.0 * mod(2.0 * a.x + 3.0 * a.y, 4.0) + mod(2.0 * b.x + 3.0 * b.y, 4.0);
}
void main() {
  vec2 px = vUv * uOut;
  vec3 col = texture2D(tScene, vUv).rgb;
  col += (bayer(floor(vUv * uLow)) / 16.0 - 0.5) * uDither / uLevels;
  col = floor(clamp(col, 0.0, 1.0) * (uLevels - 1.0) + 0.5) / (uLevels - 1.0);
  col *= uTint;
  float tf = floor(uTime * 30.0);
  float n = hash(vec2(floor(px.x * 0.5), floor(px.y * 0.5)) + tf * 1.731);
  col += (n - 0.5) * uGrain;
  vec2 v = vUv - 0.5;
  col *= 1.0 - uVignette * smoothstep(0.18, 0.75, dot(v, v) * 2.2);
  gl_FragColor = vec4(col, 1.0);
}
)";

// The post pass runs at half the output size (each of its pixels is 2x2 on screen: the picture under it is 360x272 or
// 180x136 anyway, and the grain and static were already 2x2); this blit scales it up and adds what has to be per
// screen line: the scanlines (bent by the warp like the picture), then the flash and the fade, as FS_POST had them.
const char* FS_BLIT = R"(
uniform sampler2D tPost;
uniform vec2 uOut;
uniform float uWarp;
uniform float uScan;
uniform float uFlash;
uniform float uFade;
uniform vec3 uFlashColor;
varying vec2 vUv;
void main() {
  vec3 col = texture2D(tPost, vUv).rgb;
  vec2 cw = vUv - 0.5;
  float wy = 0.5 + cw.y * (1.0 + uWarp * 0.12 * dot(cw, cw) * 4.0);
  col *= 1.0 - uScan * step(0.5, fract(wy * uOut.y * 0.5));
  col = mix(col, uFlashColor, uFlash);
  col *= 1.0 - uFade;
  gl_FragColor = vec4(col, 1.0);
}
)";

#ifdef __vita__
const char* PREFIX = "";
#else
const char* PREFIX = "precision highp float;\n";
#endif

GLuint compile(GLenum type, const std::string& src) {
  GLuint s = glCreateShader(type);
  std::string full = (type == GL_FRAGMENT_SHADER ? std::string(PREFIX) : std::string()) + src;
  const char* p = full.c_str();
  glShaderSource(s, 1, &p, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[2048] = {0};
    glGetShaderInfoLog(s, sizeof log, nullptr, log);
    plat::log("shader compile failed: %s", log);
  }
  return s;
}
GLuint link(const std::string& vs, const std::string& fs) {
  GLuint p = glCreateProgram();
  glAttachShader(p, compile(GL_VERTEX_SHADER, vs));
  glAttachShader(p, compile(GL_FRAGMENT_SHADER, fs));
  glLinkProgram(p);
  GLint ok = 0;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[2048] = {0};
    glGetProgramInfoLog(p, sizeof log, nullptr, log);
    plat::log("program link failed: %s", log);
  }
  return p;
}
void u3(GLint l, const V3& v) { if (l >= 0) glUniform3f(l, v.x, v.y, v.z); }
}  // namespace

bool Renderer::makeProg(Prog& p, bool liveLighting) {
  p.id = link(std::string(VS_COMMON) + (liveLighting ? VS_LIVE : VS_BAKED) + VS_MAIN, FS_SCENE);
  GLuint id = p.id;
  p.aPos = glGetAttribLocation(id, "aPos"); p.aNrm = glGetAttribLocation(id, "aNrm"); p.aUv = glGetAttribLocation(id, "aUv");
  p.aCol = glGetAttribLocation(id, "aCol"); p.aWa = glGetAttribLocation(id, "aWa"); p.aWb = glGetAttribLocation(id, "aWb");
  p.aWc = glGetAttribLocation(id, "aWc");
  p.uMvp = glGetUniformLocation(id, "uMvp"); p.uMv = glGetUniformLocation(id, "uMv"); p.uModel = glGetUniformLocation(id, "uModel");
  p.uAmbient = glGetUniformLocation(id, "uAmbient");
  for (int i = 0; i < 9; i++) { char n[8]; snprintf(n, sizeof n, "uCh%d", i); p.uCh[i] = glGetUniformLocation(id, n); }
  for (int i = 0; i < 4; i++) {
    char n[8];
    snprintf(n, sizeof n, "uLP%d", i); p.uLP[i] = glGetUniformLocation(id, n);
    snprintf(n, sizeof n, "uLC%d", i); p.uLC[i] = glGetUniformLocation(id, n);
  }
  p.uSteady = glGetUniformLocation(id, "uSteady"); p.uSnap = glGetUniformLocation(id, "uSnap"); p.uFog = glGetUniformLocation(id, "uFog");
  p.uLit = glGetUniformLocation(id, "uLit"); p.uBias = glGetUniformLocation(id, "uDepthBias"); p.uTwo = glGetUniformLocation(id, "uTwo");
  p.uTex = glGetUniformLocation(id, "uTex"); p.uColor = glGetUniformLocation(id, "uColor"); p.uEmissive = glGetUniformLocation(id, "uEmissive");
  p.uAffine = glGetUniformLocation(id, "uAffine"); p.uAlphaTest = glGetUniformLocation(id, "uAlphaTest");
  p.uFogColor = glGetUniformLocation(id, "uFogColor"); p.uFogOn = glGetUniformLocation(id, "uFogOn");
  return p.aPos >= 0;
}

void Renderer::locatePost(PostProg& q) {
  GLuint id = q.id;
  q.aPos = glGetAttribLocation(id, "aPos");
  q.tScene = glGetUniformLocation(id, "tScene"); q.uLow = glGetUniformLocation(id, "uLow"); q.uOut = glGetUniformLocation(id, "uOut");
  q.uTime = glGetUniformLocation(id, "uTime"); q.uVig = glGetUniformLocation(id, "uVignette"); q.uGrain = glGetUniformLocation(id, "uGrain");
  q.uScan = glGetUniformLocation(id, "uScan"); q.uStatic = glGetUniformLocation(id, "uStatic"); q.uRoll = glGetUniformLocation(id, "uRoll");
  q.uChroma = glGetUniformLocation(id, "uChroma"); q.uJitter = glGetUniformLocation(id, "uJitter"); q.uWarp = glGetUniformLocation(id, "uWarp");
  q.uFade = glGetUniformLocation(id, "uFade"); q.uFlash = glGetUniformLocation(id, "uFlash"); q.uTint = glGetUniformLocation(id, "uTint");
  q.uFlashCol = glGetUniformLocation(id, "uFlashColor"); q.uLevels = glGetUniformLocation(id, "uLevels"); q.uDither = glGetUniformLocation(id, "uDither");
}

bool Renderer::init() {
  bool ok = makeProg(baked, false) & makeProg(live, true);
  ok = castR.init() && ok;
  postFull.id = link(VS_POST, FS_POST);
  locatePost(postFull);
  postLite.id = link(VS_POST, FS_POST_LITE);
  locatePost(postLite);
  blit = link(VS_POST, FS_BLIT);
  bPos = glGetAttribLocation(blit, "aPos"); bPost = glGetUniformLocation(blit, "tPost"); bOut = glGetUniformLocation(blit, "uOut");
  bWarp = glGetUniformLocation(blit, "uWarp"); bScan = glGetUniformLocation(blit, "uScan"); bFlash = glGetUniformLocation(blit, "uFlash");
  bFade = glGetUniformLocation(blit, "uFade"); bFlashCol = glGetUniformLocation(blit, "uFlashColor");
  const float q[] = {-1, -1, 1, -1, -1, 1, 1, 1};
  glGenBuffers(1, &quad);
  glBindBuffer(GL_ARRAY_BUFFER, quad);
  glBufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW);
  const uint8_t w[4] = {255, 255, 255, 255};
  glGenTextures(1, &white);
  glBindTexture(GL_TEXTURE_2D, white);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, w);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  // [0] = the room view at 360x272, [1] = the camera feeds at half that
  for (int i = 0; i < 2; i++) {
    int w2 = i ? LOW_W / 2 : LOW_W, h2 = i ? LOW_H / 2 : LOW_H;
    glGenTextures(1, &fboTex[i]);
    glBindTexture(GL_TEXTURE_2D, fboTex[i]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w2, h2, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenRenderbuffers(1, &fboDepth[i]);
    glBindRenderbuffer(GL_RENDERBUFFER, fboDepth[i]);
#ifdef __vita__
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w2, h2);
#else
    glRenderbufferStorage(GL_RENDERBUFFER, 0x81A6 /* GL_DEPTH_COMPONENT24_OES, as deep as the Vita's */, w2, h2);
#endif
    glGenFramebuffers(1, &fbo[i]);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo[i]);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fboTex[i], 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, fboDepth[i]);
    GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (st != GL_FRAMEBUFFER_COMPLETE) plat::log("framebuffer %d incomplete: %x", i, st);
  }
  // the post pass's target (no depth)
  glGenTextures(1, &postTex);
  glBindTexture(GL_TEXTURE_2D, postTex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, OUT_W / 2, OUT_H / 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &postFbo);
  glBindFramebuffer(GL_FRAMEBUFFER, postFbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, postTex, 0);
  GLenum pst = glCheckFramebufferStatus(GL_FRAMEBUFFER);
  if (pst != GL_FRAMEBUFFER_COMPLETE) plat::log("post framebuffer incomplete: %x", pst);
  GLint postOk = 0, liteOk = 0, blitOk = 0;
  glGetProgramiv(postFull.id, GL_LINK_STATUS, &postOk);
  glGetProgramiv(postLite.id, GL_LINK_STATUS, &liteOk);
  glGetProgramiv(blit, GL_LINK_STATUS, &blitOk);
  if (!blitOk || bPos < 0) postOk = 0;
  if (!liteOk || postLite.aPos < 0) { plat::log("post: the lite pass didn't build, the full one does the office too"); postLite = postFull; }
  GLint bOk = 0, lOk = 0;
  glGetProgramiv(baked.id, GL_LINK_STATUS, &bOk);
  glGetProgramiv(live.id, GL_LINK_STATUS, &lOk);
  broken = !(ok && postOk && bOk && lOk);
  plat::log("renderer ready (%s)", broken ? "SHADER PROBLEMS" : "ok");
  return !broken;
}

namespace {
struct Item { const Entity* e; const Draw* d; const Material* m; float depth; };
// all 8 corners outside one clip plane = off screen
bool culled(const M4& mvp, const V3& a, const V3& b) {
  int out[6] = {0, 0, 0, 0, 0, 0};
  for (int i = 0; i < 8; i++) {
    V3 p((i & 1) ? b.x : a.x, (i & 2) ? b.y : a.y, (i & 4) ? b.z : a.z);
    float x = mvp.m[0] * p.x + mvp.m[4] * p.y + mvp.m[8] * p.z + mvp.m[12];
    float y = mvp.m[1] * p.x + mvp.m[5] * p.y + mvp.m[9] * p.z + mvp.m[13];
    float z = mvp.m[2] * p.x + mvp.m[6] * p.y + mvp.m[10] * p.z + mvp.m[14];
    float w = mvp.m[3] * p.x + mvp.m[7] * p.y + mvp.m[11] * p.z + mvp.m[15];
    out[0] += x < -w; out[1] += x > w; out[2] += y < -w; out[3] += y > w; out[4] += z < -w; out[5] += z > w;
  }
  for (int k = 0; k < 6; k++) if (out[k] == 8) return true;
  return false;
}
}  // namespace

namespace {
// the screen rectangle (NDC) of what's in front of the camera of a convex shape given by its corners and edges
// (corners behind it are swapped for where their edges cross just in front); false when none of it is in front
bool screenRect(const M4& vp, const V3* pts, int n, const int (*edges)[2], int ne, float r[4]) {
  const float EPS = 0.01f;
  float cx[8], cy[8], cw[8];
  for (int i = 0; i < n; i++) {
    const V3& q = pts[i];
    cx[i] = vp.m[0] * q.x + vp.m[4] * q.y + vp.m[8] * q.z + vp.m[12];
    cy[i] = vp.m[1] * q.x + vp.m[5] * q.y + vp.m[9] * q.z + vp.m[13];
    cw[i] = vp.m[3] * q.x + vp.m[7] * q.y + vp.m[11] * q.z + vp.m[15];
  }
  bool any = false;
  r[0] = r[1] = 1e30f; r[2] = r[3] = -1e30f;
  auto add = [&](float x, float y, float w) {
    float px = x / w, py = y / w;
    r[0] = std::min(r[0], px); r[1] = std::min(r[1], py); r[2] = std::max(r[2], px); r[3] = std::max(r[3], py);
    any = true;
  };
  for (int i = 0; i < n; i++) if (cw[i] > EPS) add(cx[i], cy[i], cw[i]);
  for (int k = 0; k < ne; k++) {
    int a = edges[k][0], b = edges[k][1];
    if ((cw[a] > EPS) == (cw[b] > EPS)) continue;
    float t = (EPS - cw[a]) / (cw[b] - cw[a]);
    add(cx[a] + (cx[b] - cx[a]) * t, cy[a] + (cy[b] - cy[a]) * t, EPS);
  }
  return any;
}
const int BOX_EDGES[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
const int QUAD_EDGES[4][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}};
bool boxesTouch(const V3& alo, const V3& ahi, const V3& blo, const V3& bhi) {
  return alo.x <= bhi.x && blo.x <= ahi.x && alo.y <= bhi.y && blo.y <= ahi.y && alo.z <= bhi.z && blo.z <= ahi.z;
}
}  // namespace

void Renderer::setupOffice(Scene& s) {
  office = Cell();
#ifndef __vita__
  if (getenv("TINHEART_NOCELL")) { plat::log("office cell: off (TINHEART_NOCELL)"); return; }  // test build: draw it all
#endif
  // world boxes of the shutters (raised: they sit above the doorways, in the side walls) and the blinds (the top of
  // the window, in the front wall)
  auto box = [&s](const char* name, V3& lo, V3& hi) {
    Entity* e = s.entity(name);
    if (!e || e->draws.empty()) return false;
    e->update();
    lo = V3(1e9f, 1e9f, 1e9f); hi = V3(-1e9f, -1e9f, -1e9f);
    for (const Draw& d : e->draws) {
      const Mesh& me = s.meshes[d.mesh];
      for (int c = 0; c < 8; c++) {
        V3 w = e->world.point(V3((c & 1) ? me.bmax.x : me.bmin.x, (c & 2) ? me.bmax.y : me.bmin.y, (c & 4) ? me.bmax.z : me.bmin.z));
        lo = V3(std::min(lo.x, w.x), std::min(lo.y, w.y), std::min(lo.z, w.z)); hi = V3(std::max(hi.x, w.x), std::max(hi.y, w.y), std::max(hi.z, w.z));
      }
    }
    return true;
  };
  V3 wl, wh, el, eh, bl, bh;
  if (!box("shutter_left", wl, wh) || !box("shutter_right", el, eh) || !box("blinds", bl, bh)) { plat::log("office cell: parts missing, no wall culling"); return; }
  const float M = 0.15f;      // room for the frames, and for the PS1 wobble
  float xw = wh.x, xe = el.x;  // the doorways, on the side walls' inner faces
  // a raised shutter's bottom edge is the doorway's top (a lowered one's top edge, near enough)
  float doorTop = std::max(wl.y > 1.0f ? wl.y : wh.y, el.y > 1.0f ? el.y : eh.y) + M;
  office.openings.push_back({V3(xw, -0.05f, wl.z - M), V3(xw, doorTop, wl.z - M), V3(xw, doorTop, wh.z + M), V3(xw, -0.05f, wh.z + M)});
  office.openings.push_back({V3(xe, -0.05f, el.z - M), V3(xe, doorTop, el.z - M), V3(xe, doorTop, eh.z + M), V3(xe, -0.05f, eh.z + M)});
  float zf = std::max(bl.z, bh.z) + 0.05f;  // the window, on the front wall's inner face
  float winTop = bh.y + M, winBot = 0.4f;   // (the blinds only give its top; its sill is lower than this)
  office.openings.push_back({V3(bl.x - M, winBot, zf), V3(bl.x - M, winTop, zf), V3(bh.x + M, winTop, zf), V3(bh.x + M, winBot, zf)});
  // the room: between the side walls (the shutters' planes), the front wall and the back of the building
  office.inLo = V3(xw + 0.05f, 0.0f, zf + 0.05f);
  office.inHi = V3(xe - 0.05f, 3.1f, 1.3f);
  office.lo = V3(xw - 0.25f, -0.3f, zf - 0.25f);
  office.hi = V3(xe + 0.25f, 3.5f, 1.7f);
  office.ready = true;
  plat::log("office cell: x %.2f..%.2f, front wall %.2f, doorway top %.2f, window x %.2f..%.2f top %.2f", xw, xe, zf, doorTop, bl.x, bh.x, bh.y);
}

int Renderer::openingRects(const M4& vp, float q[][4]) const {
  int n = 0;
  for (const auto& o : office.openings) {
    float* r = q[n];
    if (!screenRect(vp, o.data(), 4, QUAD_EDGES, 4, r)) continue;
    r[0] = std::max(r[0], -1.0f); r[1] = std::max(r[1], -1.0f); r[2] = std::min(r[2], 1.0f); r[3] = std::min(r[3], 1.0f);
    if (r[0] > r[2] || r[1] > r[3]) continue;  // that opening is off screen
    n++;
  }
  return n;
}

bool Renderer::officeSees(const M4& vp, const V3& lo, const V3& hi, const float (*q)[4], int nq) const {
  if (boxesTouch(lo, hi, office.lo, office.hi)) return true;
  if (nq == 0) return false;
  V3 pts[8];
  for (int c = 0; c < 8; c++) pts[c] = V3((c & 1) ? hi.x : lo.x, (c & 2) ? hi.y : lo.y, (c & 4) ? hi.z : lo.z);
  float r[4];
  if (!screenRect(vp, pts, 8, BOX_EDGES, 12, r)) return false;
  for (int k = 0; k < nq; k++)
    if (r[0] <= q[k][2] && q[k][0] <= r[2] && r[1] <= q[k][3] && q[k][1] <= r[3]) return true;
  return false;
}

int Renderer::batchRegion(const V3& lo, const V3& hi) const {
  if (office.ready && boxesTouch(lo, hi, office.lo, office.hi)) return 0;
  int ix = (int)std::floor((lo.x + hi.x) * 0.5f / BATCH_CELL), iz = (int)std::floor((lo.z + hi.z) * 0.5f / BATCH_CELL);
  return 1 + (ix + 512) * 1024 + (iz + 512);
}

bool Renderer::sawLast(const V3& f) const {
  if (!hasLastVP) return true;
  if (lastInOffice) {
    float q[4][4];
    int nq = openingRects(lastVP, q);
    if (!officeSees(lastVP, V3(f.x - 1.6f, f.y - 0.5f, f.z - 1.6f), V3(f.x + 1.6f, f.y + 2.8f, f.z + 1.6f), q, nq)) return false;
  }
  const M4& vp = lastVP;
  int out[6] = {0, 0, 0, 0, 0, 0};
  for (int i = 0; i < 8; i++) {
    V3 q(f.x + ((i & 1) ? 1.6f : -1.6f), f.y + ((i & 2) ? 2.8f : -0.5f), f.z + ((i & 4) ? 1.6f : -1.6f));
    float x = vp.m[0] * q.x + vp.m[4] * q.y + vp.m[8] * q.z + vp.m[12], y = vp.m[1] * q.x + vp.m[5] * q.y + vp.m[9] * q.z + vp.m[13];
    float z = vp.m[2] * q.x + vp.m[6] * q.y + vp.m[10] * q.z + vp.m[14], w = vp.m[3] * q.x + vp.m[7] * q.y + vp.m[11] * q.z + vp.m[15];
    out[0] += x < -w; out[1] += x > w; out[2] += y < -w; out[3] += y > w; out[4] += z < -w; out[5] += z > w;
  }
  for (int k = 0; k < 6; k++) if (out[k] == 8) return false;
  return true;
}

void Renderer::drawScene(Scene& s, const CameraView& cam, int w, int h) {
  M4 proj = M4::perspective(cam.fov, (float)w / h, cam.nearZ, cam.farZ);
  M4 view = cam.world.rigidInverse();
  M4 vp = proj * view;
  lastVP = vp;
  hasLastVP = true;
  V3 eye(cam.world.m[12], cam.world.m[13], cam.world.m[14]);
  inOffice = office.ready && eye.x > office.inLo.x && eye.x < office.inHi.x && eye.y > office.inLo.y && eye.y < office.inHi.y &&
             eye.z > office.inLo.z && eye.z < office.inHi.z;
  lastInOffice = inOffice;
  float openQ[4][4];
  int openN = inOffice ? openingRects(vp, openQ) : 0;

  // light state: ambient, the 9 baked channels, and point lights for live parts
  V3 ambient, ch[9];
  std::vector<const Light*> points;
  for (const Light& l : s.lights) {
    V3 c = l.color * l.intensity;
    if (l.kind == 0) ambient = ambient + c;
    else if (l.channel >= 0 && l.channel < 9) ch[l.channel] = c;
    if (l.kind == 1) points.push_back(&l);
  }

  std::vector<Item> items;
  for (const Entity& e : s.entities) {
    if (!e.visible) continue;
    M4 mvp = vp * e.world;
    for (const Draw& d : e.draws) {
      const Mesh& me = s.meshes[d.mesh];
      if (culled(mvp, me.bmin, me.bmax)) continue;
      if (inOffice) {  // behind the office walls, unless an opening shows it
        V3 lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
        for (int k = 0; k < 8; k++) {
          V3 w = e.world.point(V3((k & 1) ? me.bmax.x : me.bmin.x, (k & 2) ? me.bmax.y : me.bmin.y, (k & 4) ? me.bmax.z : me.bmin.z));
          lo = V3(std::min(lo.x, w.x), std::min(lo.y, w.y), std::min(lo.z, w.z)); hi = V3(std::max(hi.x, w.x), std::max(hi.y, w.y), std::max(hi.z, w.z));
        }
        if (!officeSees(vp, lo, hi, openQ, openN)) continue;
      }
      V3 c = e.world.point((me.bmin + me.bmax) * 0.5f);
      V3 vc = view.point(c);
      items.push_back({&e, &d, &s.materials[d.mat], -vc.z});
    }
  }
  std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
    bool ta = a.m->flags & MF_TRANSPARENT, tb = b.m->flags & MF_TRANSPARENT;
    if (ta != tb) return tb;
    if (ta) return a.depth > b.depth;
    bool da = a.m->flags & MF_DECAL, db = b.m->flags & MF_DECAL;
    if (da != db) return db;
    if (a.e->kind != b.e->kind) return a.e->kind < b.e->kind;
    if (a.m != b.m) return a.m < b.m;
    return a.depth < b.depth;
  });
  drawsLastFrame = (int)items.size();

  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);
  const Prog* cur = nullptr;
  const Material* curM = nullptr;  // the material state already set (items come sorted by material)
  bool fixedSet = false;           // the baked program's matrices for parts that don't move (their world is identity)
  for (const Item& it : items) {
    const Prog& p = it.e->kind == ENT_MOVING ? live : baked;
    if (&p != cur) {
      cur = &p;
      curM = nullptr;
      fixedSet = false;
      glUseProgram(p.id);
      u3(p.uAmbient, ambient);
      for (int i = 0; i < 9; i++) u3(p.uCh[i], ch[i]);
      if (p.uSteady >= 0) glUniform1f(p.uSteady, power);
      glUniform2f(p.uSnap, psx.snapX, psx.snapY);
      glUniform2f(p.uFog, s.fogNear, s.fogFar);
      u3(p.uFogColor, s.fogColor);
      glUniform1i(p.uTex, 0);
    }
    const Material& m = *it.m;
    const Mesh& me = s.meshes[it.d->mesh];
    if (&p == &live || !fixedSet) {
      M4 mv = view * it.e->world, mvp = proj * mv;
      glUniformMatrix4fv(p.uMvp, 1, GL_FALSE, mvp.m);
      glUniformMatrix4fv(p.uMv, 1, GL_FALSE, mv.m);
      fixedSet = &p == &baked;  // (baked parts all have the identity world: Entity::update)
    }
    if (&p == &live) {
      glUniformMatrix4fv(p.uModel, 1, GL_FALSE, it.e->world.m);
      // the 4 strongest point lights at this part
      V3 c = it.e->world.point((me.bmin + me.bmax) * 0.5f);
      std::vector<std::pair<float, const Light*>> best;
      for (const Light* l : points) {
        float d = length(l->pos - c);
        if (l->intensity <= 0 || (l->distance > 0 && d > l->distance + 1.0f)) continue;
        best.push_back({l->intensity / (1.0f + d * d), l});
      }
      std::sort(best.begin(), best.end(), [](auto& a, auto& b) { return a.first > b.first; });
      for (int i = 0; i < 4; i++) {
        if (i < (int)best.size()) {
          const Light* l = best[i].second;
          glUniform4f(p.uLP[i], l->pos.x, l->pos.y, l->pos.z, l->distance > 0 ? l->distance : 1000.0f);
          u3(p.uLC[i], l->color * l->intensity);
        } else {
          glUniform4f(p.uLP[i], 0, -1000, 0, 1);
          glUniform3f(p.uLC[i], 0, 0, 0);
        }
      }
    }
    if (&m != curM) {  // the material's uniforms and state, once per run of parts that share it
      curM = &m;
      if (&p == &live) glUniform1f(p.uTwo, (m.flags & MF_TWO_SIDED) ? 1.0f : 0.0f);
      glUniform1f(p.uLit, (m.flags & MF_UNLIT) ? 0.0f : 1.0f);
      glUniform4f(p.uColor, m.color.x, m.color.y, m.color.z, m.opacity);
      u3(p.uEmissive, m.emissive);
      glUniform1f(p.uAffine, (m.flags & MF_AFFINE) ? psx.affine : 0.0f);
      glUniform1f(p.uAlphaTest, m.alphaTest > 0 ? m.alphaTest : -1.0f);
      glUniform1f(p.uFogOn, (m.flags & MF_FOG) ? 1.0f : 0.0f);
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, m.tex >= 0 ? s.textures[m.tex].id : white);
      if (m.side == 2) glDisable(GL_CULL_FACE);
      else { glEnable(GL_CULL_FACE); glCullFace(m.side == 1 ? GL_FRONT : GL_BACK); }
      glDepthMask((m.flags & MF_DEPTH_WRITE) ? GL_TRUE : GL_FALSE);
      glUniform1f(p.uBias, (m.flags & MF_DECAL) ? 2e-6f : 0.0f);
      if (m.flags & MF_TRANSPARENT) {
        glEnable(GL_BLEND);
        if (m.flags & MF_ADDITIVE) glBlendFunc(GL_SRC_ALPHA, GL_ONE); else glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      } else glDisable(GL_BLEND);
    }

    glBindBuffer(GL_ARRAY_BUFFER, me.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, me.ibo);
    auto attr = [](GLint loc, int n, GLenum type, bool norm, int off) {
      if (loc < 0) return;
      glEnableVertexAttribArray(loc);
      glVertexAttribPointer(loc, n, type, norm ? GL_TRUE : GL_FALSE, VSTRIDE, (const void*)(intptr_t)off);
    };
    attr(p.aPos, 3, GL_FLOAT, false, 0);
    attr(p.aNrm, 3, GL_FLOAT, false, 12);
    attr(p.aUv, 2, GL_FLOAT, false, 24);
    attr(p.aCol, 4, GL_UNSIGNED_BYTE, true, 32);
    attr(p.aWa, 4, GL_FLOAT, false, 36);
    attr(p.aWb, 4, GL_FLOAT, false, 52);
    attr(p.aWc, 4, GL_FLOAT, false, 68);
    glDrawElements(GL_TRIANGLES, me.ni, GL_UNSIGNED_SHORT, nullptr);
  }
  glDisable(GL_BLEND);
  glDepthMask(GL_TRUE);
  for (int a = 0; a < 8; a++) glDisableVertexAttribArray(a);
  if (cast) {
    V3 camPos(cam.world.m[12], cam.world.m[13], cam.world.m[14]);
    V3 right(cam.world.m[0], cam.world.m[1], cam.world.m[2]), up(cam.world.m[4], cam.world.m[5], cam.world.m[6]);
    if (beforeCast) beforeCast();
    castR.resW = (float)w; castR.resH = (float)h;
    if (inOffice) {
      std::array<float, 16> oq;
      for (int k = 0; k < 4; k++) for (int j = 0; j < 4; j++) oq[k * 4 + j] = openQ[k][j];
      castR.canSee = [this, vp, oq, openN](const V3& lo, const V3& hi) { return officeSees(vp, lo, hi, (const float(*)[4])oq.data(), openN); };
    } else castR.canSee = nullptr;
    castR.draw(*cast, s, view, proj, camPos, right, up, psx.snapX, psx.snapY, false);
    int nOpaque = castR.drawsLastFrame;
    castR.draw(*cast, s, view, proj, camPos, right, up, psx.snapX, psx.snapY, true);
    castR.drawSprites(*cast, view, proj, right, up);
    drawsLastFrame += nOpaque + castR.drawsLastFrame;
  }
}

void Renderer::render(Scene& s, const CameraView& cam, float time, bool camFeed) {
  if (broken) {
    glBindFramebuffer(GL_FRAMEBUFFER, plat::screenFramebuffer());
    glViewport(0, 0, plat::SCREEN_W, plat::SCREEN_H);
    glClearColor(1, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    return;
  }
  double t0 = plat::now();
  int i = camFeed ? 1 : 0;
  int w = camFeed ? LOW_W / 2 : LOW_W, h = camFeed ? LOW_H / 2 : LOW_H;
  glBindFramebuffer(GL_FRAMEBUFFER, fbo[i]);
  glViewport(0, 0, w, h);
  glClearColor(0, 0, 0, 1);
  glDepthMask(GL_TRUE);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  drawScene(s, cam, w, h);
  double t1 = plat::now();

  // post pass, at half the output size
  glBindFramebuffer(GL_FRAMEBUFFER, postFbo);
  glViewport(0, 0, OUT_W / 2, OUT_H / 2);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_BLEND);
  glDepthMask(GL_FALSE);
  bool feedFx = fx.warp != 0 || fx.jitter != 0 || fx.chroma != 0 || fx.staticAmt != 0 || fx.roll != 0;
  const PostProg& pp = feedFx ? postFull : postLite;
  auto f1 = [](GLint l, float v) { if (l >= 0) glUniform1f(l, v); };
  glUseProgram(pp.id);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, fboTex[i]);
  glUniform1i(pp.tScene, 0);
  glUniform2f(pp.uLow, (float)w, (float)h);
  glUniform2f(pp.uOut, (float)OUT_W, (float)OUT_H);
  f1(pp.uTime, time);
  f1(pp.uVig, fx.vignette); f1(pp.uGrain, fx.grain); f1(pp.uScan, fx.scan); f1(pp.uStatic, fx.staticAmt);
  f1(pp.uRoll, fx.roll); f1(pp.uChroma, fx.chroma); f1(pp.uJitter, fx.jitter); f1(pp.uWarp, fx.warp);
  glUniform3f(pp.uTint, fx.tint.x, fx.tint.y, fx.tint.z);
  f1(pp.uLevels, psx.levels); f1(pp.uDither, psx.dither);
  glBindBuffer(GL_ARRAY_BUFFER, quad);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
  glEnableVertexAttribArray(pp.aPos);
  glVertexAttribPointer(pp.aPos, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glDisableVertexAttribArray(pp.aPos);

  // to the screen: the 4:3 picture centred, black bars either side
  glBindFramebuffer(GL_FRAMEBUFFER, plat::screenFramebuffer());
  glViewport(0, 0, plat::SCREEN_W, plat::SCREEN_H);
  glClearColor(0, 0, 0, 1);
  glDepthMask(GL_TRUE);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glViewport((plat::SCREEN_W - OUT_W) / 2, (plat::SCREEN_H - OUT_H) / 2, OUT_W, OUT_H);
  glUseProgram(blit);
  glBindTexture(GL_TEXTURE_2D, postTex);
  glUniform1i(bPost, 0);
  glUniform2f(bOut, (float)OUT_W, (float)OUT_H);
  f1(bWarp, fx.warp); f1(bScan, fx.scan); f1(bFlash, fx.flash); f1(bFade, fx.fade);
  glUniform3f(bFlashCol, fx.flashColor.x, fx.flashColor.y, fx.flashColor.z);
  glEnableVertexAttribArray(bPos);
  glVertexAttribPointer(bPos, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glDisableVertexAttribArray(bPos);
  glEnable(GL_DEPTH_TEST);
  msScene = (t1 - t0) * 1000;
  msPost = (plat::now() - t1) * 1000;
}
