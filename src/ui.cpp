#include "ui.h"
#include "platform.h"
#include <cstring>

namespace {
const char* VS = R"(
attribute vec2 aPos;
attribute vec2 aUv;
attribute vec4 aCol;
varying vec2 vUv;
varying vec4 vC;
void main() {
  vUv = aUv;
  vC = aCol;
  gl_Position = vec4(aPos.x / 480.0 - 1.0, 1.0 - aPos.y / 272.0, 0.0, 1.0);
}
)";
const char* FS = R"(
uniform sampler2D uTex;
uniform float uImg;
varying vec2 vUv;
varying vec4 vC;
void main() {
  vec4 tx = texture2D(uTex, vUv);
  gl_FragColor = mix(vec4(vC.rgb, vC.a * tx.a), vec4(tx.rgb * vC.rgb, tx.a * vC.a), uImg);
}
)";
#ifdef __vita__
const char* PREFIX = "";
#else
const char* PREFIX = "precision highp float;\n";
#endif
GLuint sh(GLenum t, const std::string& src) {
  GLuint s = glCreateShader(t);
  std::string full = (t == GL_FRAGMENT_SHADER ? std::string(PREFIX) : std::string()) + src;
  const char* p = full.c_str();
  glShaderSource(s, 1, &p, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) { char log[1024] = {0}; glGetShaderInfoLog(s, sizeof log, nullptr, log); plat::log("ui shader: %s", log); }
  return s;
}
uint32_t nextCode(const std::string& s, size_t& i) {
  unsigned char c = s[i++];
  if (c < 0x80) return c;
  int n = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : 3;
  uint32_t cp = c & (0x3F >> n);
  while (n-- > 0 && i < s.size()) cp = (cp << 6) | (s[i++] & 0x3F);
  return cp;
}
}  // namespace

const Ui::Glyph* Ui::Font::find(uint32_t c) const {
  for (auto& g : glyphs) if (g.first == c) return &g.second;
  return nullptr;
}

bool Ui::init() {
  std::vector<uint8_t> d = plat::readFile("assets/vt323.fnt");
  if (d.size() < 9 || std::memcmp(d.data(), "FNT1", 4)) { plat::log("ui: no font"); return false; }
  const uint8_t* p = d.data() + 4;
  auto u8 = [&]() { return *p++; };
  auto u16 = [&]() { uint16_t v; std::memcpy(&v, p, 2); p += 2; return v; };
  aw = u16(); ah = u16();
  int ns = u8();
  for (int i = 0; i < ns; i++) {
    Font f;
    f.px = u8(); f.line = u8(); f.ascent = u8();
    int ng = u16();
    for (int k = 0; k < ng; k++) {
      Glyph g;
      uint32_t code = u16();
      g.x = u16(); g.y = u16(); g.w = u8(); g.h = u8(); g.xoff = (int8_t)u8(); g.yoff = (int8_t)u8(); g.adv = u8();
      f.glyphs.push_back({code, g});
    }
    fonts.push_back(f);
  }
  std::vector<uint8_t> rgba((size_t)aw * ah * 4);
  for (int i = 0; i < aw * ah; i++) { rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 255; rgba[i * 4 + 3] = p[i]; }
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, aw, ah, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  prog = glCreateProgram();
  glAttachShader(prog, sh(GL_VERTEX_SHADER, VS));
  glAttachShader(prog, sh(GL_FRAGMENT_SHADER, FS));
  glLinkProgram(prog);
  aPos = glGetAttribLocation(prog, "aPos"); aUv = glGetAttribLocation(prog, "aUv"); aCol = glGetAttribLocation(prog, "aCol");
  uTex = glGetUniformLocation(prog, "uTex"); uImg = glGetUniformLocation(prog, "uImg");
  glGenBuffers(1, &vbo);
  return true;
}

void Ui::begin() { verts.clear(); segs.clear(); }

void Ui::image(GLuint t, float x, float y, float w, float h, float alpha) {
  if (!t) return;
  use(t, true);
  const float q[6][4] = {{x, y, 0, 0}, {x + w, y, 1, 0}, {x, y + h, 0, 1}, {x + w, y, 1, 0}, {x + w, y + h, 1, 1}, {x, y + h, 0, 1}};
  for (auto& v : q) verts.insert(verts.end(), {v[0], v[1], v[2], v[3], 1, 1, 1, alpha});
}

void Ui::quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, V3 c, float a) {
  use(tex, false);
  const float q[6][4] = {{x, y, u0, v0}, {x + w, y, u1, v0}, {x, y + h, u0, v1}, {x + w, y, u1, v0}, {x + w, y + h, u1, v1}, {x, y + h, u0, v1}};
  for (auto& v : q) { verts.insert(verts.end(), {v[0], v[1], v[2], v[3], c.x, c.y, c.z, a}); }
}

float Ui::width(int size, const std::string& s) const {
  if (size < 0 || size >= (int)fonts.size()) return 0;
  float w = 0;
  for (size_t i = 0; i < s.size();) { const Glyph* g = fonts[size].find(nextCode(s, i)); if (g) w += g->adv; }
  return w;
}

void Ui::text(int size, float x, float y, const std::string& s, V3 color, float alpha, int align, bool shadow) {
  if (size < 0 || size >= (int)fonts.size()) return;
  const Font& f = fonts[size];
  if (align != AL_LEFT) x -= width(size, s) * (align == AL_CENTER ? 0.5f : 1.0f);
  x = (float)(int)x; y = (float)(int)y;
  float sh = size == FS_BIG ? 3 : 2;
  for (int pass = shadow ? 0 : 1; pass < 2; pass++) {
    float cx = x + (pass == 0 ? sh : 0), cy = y + (pass == 0 ? sh : 0);
    V3 col = pass == 0 ? V3(0, 0, 0) : color;
    for (size_t i = 0; i < s.size();) {
      const Glyph* g = f.find(nextCode(s, i));
      if (!g) continue;
      if (g->w > 0)
        quad(cx + g->xoff, cy + g->yoff, (float)g->w, (float)g->h, (float)g->x / aw, (float)g->y / ah, (float)(g->x + g->w) / aw,
             (float)(g->y + g->h) / ah, col, alpha);
      cx += g->adv;
    }
  }
}

void Ui::rect(float x, float y, float w, float h, V3 color, float alpha) {
  float u = (aw - 2.0f) / aw, v = (ah - 2.0f) / ah;
  quad(x, y, w, h, u, v, u, v, color, alpha);
}

std::vector<std::string> Ui::wrap(int size, const std::string& s, float maxW) const {
  std::vector<std::string> out;
  size_t start = 0;
  while (start <= s.size()) {
    size_t nl = s.find('\n', start);
    std::string para = s.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
    std::string line;
    size_t i = 0;
    while (i < para.size()) {
      size_t sp = para.find(' ', i);
      std::string word = para.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
      std::string trial = line.empty() ? word : line + " " + word;
      if (!line.empty() && width(size, trial) > maxW) { out.push_back(line); line = word; }
      else line = trial;
      if (sp == std::string::npos) break;
      i = sp + 1;
    }
    out.push_back(line);
    if (nl == std::string::npos) break;
    start = nl + 1;
  }
  return out;
}

void Ui::frame(float x, float y, float w, float h, float th, V3 color, float alpha) {
  rect(x, y, w, th, color, alpha);
  rect(x, y + h - th, w, th, color, alpha);
  rect(x, y + th, th, h - 2 * th, color, alpha);
  rect(x + w - th, y + th, th, h - 2 * th, color, alpha);
}

void Ui::end() {
  if (verts.empty()) return;
  glBindFramebuffer(GL_FRAMEBUFFER, plat::screenFramebuffer());
  glViewport(0, 0, plat::SCREEN_W, plat::SCREEN_H);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glUseProgram(prog);
  glActiveTexture(GL_TEXTURE0);
  glUniform1i(uTex, 0);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_DYNAMIC_DRAW);
  glEnableVertexAttribArray(aPos);
  glVertexAttribPointer(aPos, 2, GL_FLOAT, GL_FALSE, 32, (const void*)0);
  glEnableVertexAttribArray(aUv);
  glVertexAttribPointer(aUv, 2, GL_FLOAT, GL_FALSE, 32, (const void*)8);
  glEnableVertexAttribArray(aCol);
  glVertexAttribPointer(aCol, 4, GL_FLOAT, GL_FALSE, 32, (const void*)16);
  for (size_t i = 0; i < segs.size(); i++) {
    size_t a = segs[i].start / 8, b = (i + 1 < segs.size() ? segs[i + 1].start : verts.size()) / 8;
    if (b <= a) continue;
    glBindTexture(GL_TEXTURE_2D, segs[i].tex);
    glUniform1f(uImg, segs[i].img ? 1.0f : 0.0f);
    glDrawArrays(GL_TRIANGLES, (GLint)a, (GLsizei)(b - a));
  }
  glDisableVertexAttribArray(aPos); glDisableVertexAttribArray(aUv); glDisableVertexAttribArray(aCol);
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
  verts.clear(); segs.clear();
}
