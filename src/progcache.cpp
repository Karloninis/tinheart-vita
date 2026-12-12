#include "progcache.h"
#include "platform.h"
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
uint64_t fnv(const void* data, size_t n, uint64_t h = 1469598103934665603ULL) {
  const unsigned char* c = (const unsigned char*)data;
  for (size_t i = 0; i < n; i++) { h ^= c[i]; h *= 1099511628211ULL; }
  return h;
}
GLuint compile(GLenum type, const std::string& src, const char* tag) {
  GLuint s = glCreateShader(type);
  const char* p = src.c_str();
  glShaderSource(s, 1, &p, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[2048] = {0};
    glGetShaderInfoLog(s, sizeof log, nullptr, log);
    plat::log("shader %s (%s) didn't compile: %s", tag, type == GL_VERTEX_SHADER ? "vertex" : "fragment", log);
  }
  return s;
}

#ifdef __vita__
// a cached program: "THPROG02", the vertex and fragment shader sizes, a checksum of both, then vitaGL's binaries of the two
// compiled shaders (vglGetShaderBinary). They go back in through glShaderBinary as Cg shaders, so attaching them gives
// the attributes the same slots the GLSL compile gave them (the order the compiled shader lists them in)
const char MAGIC[8] = {'T', 'H', 'P', 'R', 'O', 'G', '0', '2'};
constexpr size_t HEAD = 8 + 4 + 4 + 8;

GLuint fromCache(const std::vector<uint8_t>& bin, const char* tag) {
  if (bin.size() <= HEAD || memcmp(bin.data(), MAGIC, 8) != 0) return 0;
  uint32_t vl = 0, fl = 0;
  uint64_t sum = 0;
  memcpy(&vl, bin.data() + 8, 4);
  memcpy(&fl, bin.data() + 12, 4);
  memcpy(&sum, bin.data() + 16, 8);
  if (vl == 0 || fl == 0 || (uint64_t)HEAD + vl + fl != bin.size() || fnv(bin.data() + HEAD, vl + fl) != sum) {
    plat::log("shader %s: the cached copy is damaged, compiling it again", tag);
    return 0;
  }
  GLuint vs = glCreateShader(GL_CG_VERTEX_SHADER_EXT), fs = glCreateShader(GL_CG_FRAGMENT_SHADER_EXT);
  glShaderBinary(1, &vs, 0, bin.data() + HEAD, (GLsizei)vl);
  glShaderBinary(1, &fs, 0, bin.data() + HEAD + vl, (GLsizei)fl);
  GLuint p = glCreateProgram();
  glAttachShader(p, vs);
  glAttachShader(p, fs);
  glLinkProgram(p);
  glDeleteShader(vs);  // only marked: they go with the program
  glDeleteShader(fs);
  GLint ok = 0;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (ok) return p;
  glDeleteProgram(p);
  plat::log("shader %s: the cached copy didn't link, compiling it again", tag);
  return 0;
}

void toCache(const char* name, GLuint vs, GLuint fs, const char* tag) {
  // vitaGL writes a whole shader without looking at the size it's given, so the buffer is generous (they're a few KB);
  // it's only needed the first time a program is built, so it isn't kept
  std::vector<uint8_t> buf(HEAD + (2u << 20));
  const GLsizei half = (GLsizei)((buf.size() - HEAD) / 2);
  GLsizei vl = 0, fl = 0;
  vglGetShaderBinary(vs, half, &vl, buf.data() + HEAD);
  if (vl <= 0 || vl > half) return;
  vglGetShaderBinary(fs, half, &fl, buf.data() + HEAD + vl);
  if (fl <= 0 || fl > half) return;
  uint32_t a = (uint32_t)vl, b = (uint32_t)fl;
  uint64_t sum = fnv(buf.data() + HEAD, a + b);
  memcpy(buf.data(), MAGIC, 8);
  memcpy(buf.data() + 8, &a, 4);
  memcpy(buf.data() + 12, &b, 4);
  memcpy(buf.data() + 16, &sum, 8);
  if (!plat::writeCache(name, buf.data(), HEAD + a + b)) plat::log("shader %s: couldn't keep it in the cache", tag);
}
#endif
}  // namespace

GLuint buildProgram(const char* tag, const std::string& vs, const std::string& fs) {
#ifdef __vita__
  char name[64];
  std::string both = vs + '\x01' + fs;
  snprintf(name, sizeof name, "%s-%016llx.bin", tag, (unsigned long long)fnv(both.data(), both.size()));
  if (GLuint p = fromCache(plat::readCache(name), tag)) return p;
#endif
  GLuint v = compile(GL_VERTEX_SHADER, vs, tag), f = compile(GL_FRAGMENT_SHADER, fs, tag);
  GLuint p = glCreateProgram();
  glAttachShader(p, v);
  glAttachShader(p, f);
  glLinkProgram(p);
  GLint ok = 0;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[2048] = {0};
    glGetProgramInfoLog(p, sizeof log, nullptr, log);
    plat::log("program %s didn't link: %s", tag, log);
    return p;
  }
#ifdef __vita__
  toCache(name, v, f, tag);
#endif
  return p;
}
