// Headless desktop test build: Mesa GLES2 through surfaceless EGL, drawing into an offscreen 960x544 "screen"
// framebuffer. Input comes from a script on the command line, frames are written out as PNGs:
//   tinheart_test --data DIR --script "yaw=0.6;frames=40;shot=a.png;yaw=-0.6;frames=40;shot=b.png"
#ifndef __vita__
#include "platform.h"
#include "gl.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace plat {
static EGLDisplay dpy;
static EGLContext ctx;
static GLuint screenFbo, screenTex, screenDepth;
static std::string dataDir = ".", savePath = "/tmp/tinheart_save.txt", wavPath, framesDir;  // --frames DIR: every frame as DIR/00000.jpg...
static int frameNo = 0;
static FILE* wav = nullptr;
static uint32_t wavFrames = 0;
static std::vector<Script> script;
static size_t scriptPos = 0;
static double fakeTime = 0;

static void parseScript(const char* s) {
  Script cur;
  std::string all(s), tok;
  size_t i = 0;
  while (i <= all.size()) {
    size_t j = all.find(';', i);
    if (j == std::string::npos) j = all.size();
    tok = all.substr(i, j - i);
    i = j + 1;
    size_t eq = tok.find('=');
    if (eq == std::string::npos) continue;
    std::string k = tok.substr(0, eq), v = tok.substr(eq + 1);
    if (k == "yaw") { cur.yaw = (float)atof(v.c_str()); cur.hasYaw = true; }
    else if (k == "frames") cur.frames = atoi(v.c_str());
    else if (k == "cam") cur.cam = atoi(v.c_str());
    else if (k == "char") cur.ch = v;
    else if (k == "early") cur.early = atoi(v.c_str()) != 0;
    else if (k == "press" || k == "hold") {  // buttons, space or + separated: L R SQ CI CR TR UP DN LT RT ST SE
      uint32_t m = 0;
      std::string w;
      for (size_t c = 0; c <= v.size(); c++) {
        if (c == v.size() || v[c] == ' ' || v[c] == '+') {
          for (auto& kv : std::vector<std::pair<std::string, uint32_t>>{{"L", B_L}, {"R", B_R}, {"SQ", B_SQUARE}, {"CI", B_CIRCLE}, {"CR", B_CROSS},
                                                                         {"TR", B_TRIANGLE}, {"UP", B_UP}, {"DN", B_DOWN}, {"LT", B_LEFT}, {"RT", B_RIGHT},
                                                                         {"ST", B_START}, {"SE", B_SELECT}})
            if (w == kv.first) m |= kv.second;
          w.clear();
        } else w += v[c];
      }
      if (k == "press") cur.press |= m; else cur.hold |= m;
    }
    else if (k == "tap") { sscanf(v.c_str(), "%f,%f", &cur.tapX, &cur.tapY); }
    else if (k == "shot") { cur.shot = v; script.push_back(cur); cur = Script(); }
    else cur.cmds.push_back({k, v});
  }
}

bool init(int argc, char** argv) {
  for (int i = 1; i < argc - 1; i++) {
    if (!strcmp(argv[i], "--data")) dataDir = argv[i + 1];
    if (!strcmp(argv[i], "--script")) parseScript(argv[i + 1]);
    if (!strcmp(argv[i], "--save")) savePath = argv[i + 1];
    if (!strcmp(argv[i], "--wav")) wavPath = argv[i + 1];
    if (!strcmp(argv[i], "--frames")) framesDir = argv[i + 1];
  }
  auto gpd = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
  dpy = gpd(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
  EGLint maj, min;
  if (!eglInitialize(dpy, &maj, &min)) return false;
  eglBindAPI(EGL_OPENGL_ES_API);
  EGLint xa[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
  ctx = eglCreateContext(dpy, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, xa);
  if (!eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) return false;
  glGenTextures(1, &screenTex);
  glBindTexture(GL_TEXTURE_2D, screenTex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SCREEN_W, SCREEN_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glGenRenderbuffers(1, &screenDepth);
  glBindRenderbuffer(GL_RENDERBUFFER, screenDepth);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, SCREEN_W, SCREEN_H);
  glGenFramebuffers(1, &screenFbo);
  glBindFramebuffer(GL_FRAMEBUFFER, screenFbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, screenTex, 0);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, screenDepth);
  log("GL %s | %s", glGetString(GL_RENDERER), glGetString(GL_VERSION));
  return true;
}
static void wavHeader() {
  uint32_t data = wavFrames * 4, riff = 36 + data, fmt = 16, rate = 48000, bps = 48000 * 4;
  uint16_t pcm = 1, ch = 2, align = 4, bits = 16;
  fseek(wav, 0, SEEK_SET);
  fwrite("RIFF", 1, 4, wav); fwrite(&riff, 4, 1, wav); fwrite("WAVEfmt ", 1, 8, wav); fwrite(&fmt, 4, 1, wav);
  fwrite(&pcm, 2, 1, wav); fwrite(&ch, 2, 1, wav); fwrite(&rate, 4, 1, wav); fwrite(&bps, 4, 1, wav); fwrite(&align, 2, 1, wav); fwrite(&bits, 2, 1, wav);
  fwrite("data", 1, 4, wav); fwrite(&data, 4, 1, wav);
  fseek(wav, 0, SEEK_END);
}
bool audioStart(AudioFill, void*) { return false; }
void audioStop() {}
bool audioThreaded() { return false; }
void audioSink(const int16_t* buf, int frames) {
  if (wavPath.empty()) return;
  if (!wav) { wav = fopen(wavPath.c_str(), "wb"); if (!wav) { wavPath.clear(); return; } wavHeader(); }
  fwrite(buf, 4, frames, wav);
  wavFrames += frames;
}
void shutdown() { if (wav) { wavHeader(); fclose(wav); wav = nullptr; } eglTerminate(dpy); }
bool running() { return scriptPos < script.size(); }
static uint32_t pendingPress = 0;
void poll(Input& in) { in = Input(); in.pressed = pendingPress; pendingPress = 0; }
void queuePress(uint32_t b) { pendingPress |= b; }
void quit() { script.clear(); }
void present() {
  fakeTime += 1.0 / 30.0;
  if (framesDir.empty()) return;
  // film every frame (the trailer): JPEG, quality 92; frame N <-> the --wav mix from N/30 s
  static std::vector<uint8_t> px(SCREEN_W * SCREEN_H * 4), rgb(SCREEN_W * SCREEN_H * 3);
  glBindFramebuffer(GL_FRAMEBUFFER, screenFbo);
  glReadPixels(0, 0, SCREEN_W, SCREEN_H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
  for (int y = 0; y < SCREEN_H; y++) {
    const uint8_t* s = &px[(SCREEN_H - 1 - y) * SCREEN_W * 4];
    uint8_t* d = &rgb[y * SCREEN_W * 3];
    for (int x = 0; x < SCREEN_W; x++) { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; s += 4; d += 3; }
  }
  char path[1024];
  snprintf(path, sizeof path, "%s/%05d.jpg", framesDir.c_str(), frameNo++);
  stbi_write_jpg(path, SCREEN_W, SCREEN_H, 3, rgb.data(), 92);
}
double now() { return fakeTime; }

// ---- the helper thread: on the spot, unless TINHEART_THREADS=1 (a real thread, for -fsanitize=thread)
namespace {
struct Worker {  // made once and never freed (a condition variable destroyed at exit with a waiter on it hangs)
  std::mutex m;
  std::condition_variable cv;
  void (*fn)(void*) = nullptr;
  void* arg = nullptr;
  bool has = false, busy = false;
};
Worker* worker = nullptr;
}  // namespace
void workerStart(void (*fn)(void*), void* arg) {
  static const bool threads = getenv("TINHEART_THREADS") != nullptr;
  if (!threads) { fn(arg); return; }
  if (!worker) {
    log("worker thread: on (TINHEART_THREADS)");
    worker = new Worker();
    std::thread([] {
      Worker& w = *worker;
      for (;;) {
        std::unique_lock<std::mutex> lk(w.m);
        w.cv.wait(lk, [&w] { return w.has; });
        w.has = false;
        void (*f)(void*) = w.fn;
        void* a = w.arg;
        lk.unlock();
        f(a);
        lk.lock();
        w.busy = false;
        w.cv.notify_all();
      }
    }).detach();
  }
  std::lock_guard<std::mutex> lk(worker->m);
  worker->fn = fn; worker->arg = arg; worker->has = true; worker->busy = true;
  worker->cv.notify_all();
}
void workerWait() {
  if (!worker) return;
  std::unique_lock<std::mutex> lk(worker->m);
  worker->cv.wait(lk, [] { return !worker->busy; });
}

std::vector<uint8_t> readFile(const std::string& rel) {
  std::vector<uint8_t> out;
  FILE* f = fopen((dataDir + "/" + rel).c_str(), "rb");
  if (!f) return out;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  out.resize(n);
  if (fread(out.data(), 1, n, f) != (size_t)n) out.clear();
  fclose(f);
  return out;
}

std::vector<uint8_t> readSave() {
  std::vector<uint8_t> out;
  FILE* f = fopen(savePath.c_str(), "rb");
  if (!f) return out;
  int c;
  while ((c = fgetc(f)) != EOF) out.push_back((uint8_t)c);
  fclose(f);
  return out;
}
bool writeSave(const std::vector<uint8_t>& d) {
  std::string tmp = savePath + ".tmp";
  FILE* f = fopen(tmp.c_str(), "wb");
  if (!f) return false;
  bool ok = fwrite(d.data(), 1, d.size(), f) == d.size();
  fclose(f);
  return ok && rename(tmp.c_str(), savePath.c_str()) == 0;
}

// the test build keeps no shader cache (desktop GL compiles from source every run)
void cachePrepare(const std::string&) {}
void cacheDone() {}
std::vector<uint8_t> readCache(const std::string&) { return {}; }
bool writeCache(const std::string&, const void*, size_t) { return false; }

void log(const char* fmt, ...) {
  va_list a;
  va_start(a, fmt);
  fprintf(stderr, "[tinheart] ");
  vfprintf(stderr, fmt, a);
  fprintf(stderr, "\n");
  va_end(a);
}

bool nextScriptStep(Script& out) {
  if (scriptPos >= script.size()) return false;
  out = script[scriptPos++];
  return true;
}

void screenshot(const std::string& path) {
  std::vector<uint8_t> px(SCREEN_W * SCREEN_H * 4), flip(px.size());
  glBindFramebuffer(GL_FRAMEBUFFER, screenFbo);
  glReadPixels(0, 0, SCREEN_W, SCREEN_H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
  for (int y = 0; y < SCREEN_H; y++) memcpy(&flip[y * SCREEN_W * 4], &px[(SCREEN_H - 1 - y) * SCREEN_W * 4], SCREEN_W * 4);
  stbi_write_png(path.c_str(), SCREEN_W, SCREEN_H, 4, flip.data(), SCREEN_W * 4);
}
// the renderer binds framebuffer 0 for "the screen"; on desktop that's our offscreen one
unsigned screenFramebuffer() { return screenFbo; }
}  // namespace plat
#endif
