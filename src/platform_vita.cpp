// PS Vita platform: vitaGL on the 960x544 screen, SceCtrl pads and the front touch panel.
#ifdef __vita__
#include "platform.h"
#include "gl.h"
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/rtc.h>
#include <psp2/power.h>
#include <psp2/apputil.h>
#include <psp2/kernel/clib.h>
#include <psp2/io/stat.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/dirent.h>
#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/cpu.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace plat {
static uint32_t prevButtons = 0;

bool init(int, char**) {
  sceIoMkdir("ux0:data/tinheart", 0777);  // log.txt (shader errors etc.) and save.txt go here
  if (FILE* f = fopen("ux0:data/tinheart/log.txt", "w")) fclose(f);  // a fresh log each run
  // a little more speed for the GPU and CPU (the same clocks most homebrew ports use)
  scePowerSetArmClockFrequency(444);
  scePowerSetBusClockFrequency(222);
  scePowerSetGpuClockFrequency(222);
  scePowerSetGpuXbarClockFrequency(166);
  vglSetupRuntimeShaderCompiler(SHARK_OPT_UNSAFE, GL_TRUE, GL_FALSE, GL_TRUE);  // full precision: vertex snapping needs it
  vglInitExtended(0, SCREEN_W, SCREEN_H, 0x1800000, SCE_GXM_MULTISAMPLE_NONE);
  vglWaitVblankStart(GL_TRUE);
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
  sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
  return true;
}
void shutdown() { sceKernelExitProcess(0); }
bool running() { return true; }

static float axis(uint8_t v) {
  float f = (v - 128.0f) / 127.0f;
  float a = f < 0 ? -f : f;
  if (a < 0.18f) return 0;  // dead zone
  return (f < 0 ? -1 : 1) * (a - 0.18f) / 0.82f;
}

void poll(Input& in) {
  SceCtrlData c;
  sceCtrlPeekBufferPositive(0, &c, 1);
  uint32_t b = 0;
  if (c.buttons & SCE_CTRL_UP) b |= B_UP;
  if (c.buttons & SCE_CTRL_DOWN) b |= B_DOWN;
  if (c.buttons & SCE_CTRL_LEFT) b |= B_LEFT;
  if (c.buttons & SCE_CTRL_RIGHT) b |= B_RIGHT;
  if (c.buttons & SCE_CTRL_CROSS) b |= B_CROSS;
  if (c.buttons & SCE_CTRL_CIRCLE) b |= B_CIRCLE;
  if (c.buttons & SCE_CTRL_SQUARE) b |= B_SQUARE;
  if (c.buttons & SCE_CTRL_TRIANGLE) b |= B_TRIANGLE;
  if (c.buttons & SCE_CTRL_LTRIGGER) b |= B_L;
  if (c.buttons & SCE_CTRL_RTRIGGER) b |= B_R;
  if (c.buttons & SCE_CTRL_START) b |= B_START;
  if (c.buttons & SCE_CTRL_SELECT) b |= B_SELECT;
  in.pressed = b & ~prevButtons;
  in.held = b;
  prevButtons = b;
  in.lx = axis(c.lx); in.ly = axis(c.ly); in.rx = axis(c.rx); in.ry = axis(c.ry);
  SceTouchData t;
  sceTouchPeek(SCE_TOUCH_PORT_FRONT, &t, 1);
  in.touches = t.reportNum > 2 ? 2 : t.reportNum;
  // the front panel reports 1920x1088
  for (int i = 0; i < in.touches; i++) { in.tx[i] = t.report[i].x * 0.5f; in.ty[i] = t.report[i].y * 0.5f; }
}

void present() { vglSwapBuffers(GL_FALSE); }

// ---- the helper thread (animation): waits on "go", runs the job, signals "done"
namespace {
SceUID workerThread = -1, workerGo = -1, workerDone = -1;
void (*workerFn)(void*) = nullptr;
void* workerArg = nullptr;
bool workerBusy = false;
int workerMain(SceSize, void*) {
  for (;;) {
    if (sceKernelWaitSema(workerGo, 1, nullptr) < 0) return 0;
    workerFn(workerArg);
    sceKernelSignalSema(workerDone, 1);
  }
}
}  // namespace
void workerStart(void (*fn)(void*), void* arg) {
  if (workerThread == -1) {
    workerGo = sceKernelCreateSema("tinheart_work_go", 0, 0, 1, nullptr);
    workerDone = sceKernelCreateSema("tinheart_work_done", 0, 0, 1, nullptr);
    if (workerGo >= 0 && workerDone >= 0)
      workerThread = sceKernelCreateThread("tinheart_worker", workerMain, 0x10000100, 0x40000, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr);
    if (workerThread >= 0 && sceKernelStartThread(workerThread, 0, nullptr) < 0) workerThread = -2;
    if (workerThread < 0) { workerThread = -2; log("worker thread: couldn't start, the animation runs on the main thread"); }
    else log("worker thread: animation on the third core");
  }
  if (workerThread < 0) { fn(arg); return; }  // no thread: run it here
  workerFn = fn; workerArg = arg; workerBusy = true;
  sceKernelSignalSema(workerGo, 1);
}
void workerWait() {
  if (!workerBusy) return;
  sceKernelWaitSema(workerDone, 1, nullptr);
  workerBusy = false;
}

double now() {
  SceRtcTick tick;
  sceRtcGetCurrentTick(&tick);
  return (double)tick.tick / 1000000.0;
}

std::vector<uint8_t> readFile(const std::string& rel) {
  std::vector<uint8_t> out;
  FILE* f = fopen(("app0:" + rel).c_str(), "rb");
  if (!f) return out;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  out.resize(n);
  fread(out.data(), 1, n, f);
  fclose(f);
  return out;
}

static const char* SAVE = "ux0:data/tinheart/save.txt";
std::vector<uint8_t> readSave() {
  std::vector<uint8_t> out;
  FILE* f = fopen(SAVE, "rb");
  if (!f) return out;
  int c;
  while ((c = fgetc(f)) != EOF) out.push_back((uint8_t)c);
  fclose(f);
  return out;
}
bool writeSave(const std::vector<uint8_t>& d) {
  const char* tmp = "ux0:data/tinheart/save.tmp";
  FILE* f = fopen(tmp, "wb");
  if (!f) return false;
  bool ok = fwrite(d.data(), 1, d.size(), f) == d.size();
  fclose(f);
  if (!ok) return false;
  sceIoRemove(SAVE);
  return sceIoRename(tmp, SAVE) >= 0;
}
static const char* CACHE = "ux0:data/tinheart/cache";
static std::string cacheFile(const char* n) { return std::string(CACHE) + "/" + n; }
void cachePrepare(const std::string& build) {
  sceIoMkdir(CACHE, 0777);
  std::string was;
  if (FILE* f = fopen(cacheFile("build.txt").c_str(), "rb")) { int c; while ((c = fgetc(f)) != EOF) was += (char)c; fclose(f); }
  SceIoStat st;
  bool crashed = sceIoGetstat(cacheFile("loading").c_str(), &st) >= 0;
  if (was != build || crashed) {
    if (crashed) log("the last start didn't finish loading: clearing the shader cache");
    SceUID d = sceIoDopen(CACHE);
    if (d >= 0) {
      SceIoDirent e;
      std::vector<std::string> names;
      memset(&e, 0, sizeof e);
      while (sceIoDread(d, &e) > 0) {
        if (!SCE_S_ISDIR(e.d_stat.st_mode)) names.push_back(e.d_name);
        memset(&e, 0, sizeof e);
      }
      sceIoDclose(d);
      for (const std::string& n : names) sceIoRemove(cacheFile(n.c_str()).c_str());
    }
    if (FILE* f = fopen(cacheFile("build.txt").c_str(), "wb")) { fwrite(build.data(), 1, build.size(), f); fclose(f); }
  }
  if (FILE* f = fopen(cacheFile("loading").c_str(), "wb")) fclose(f);
}
void cacheDone() { sceIoRemove(cacheFile("loading").c_str()); }
std::vector<uint8_t> readCache(const std::string& name) {
  std::vector<uint8_t> out;
  FILE* f = fopen((std::string(CACHE) + "/" + name).c_str(), "rb");
  if (!f) return out;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (n > 0) { out.resize(n); if (fread(out.data(), 1, n, f) != (size_t)n) out.clear(); }
  fclose(f);
  return out;
}
bool writeCache(const std::string& name, const void* data, size_t n) {
  std::string path = std::string(CACHE) + "/" + name, tmp = path + ".tmp";
  FILE* f = fopen(tmp.c_str(), "wb");
  if (!f) return false;
  bool ok = fwrite(data, 1, n, f) == n;
  fclose(f);
  if (!ok) { sceIoRemove(tmp.c_str()); return false; }
  sceIoRemove(path.c_str());
  return sceIoRename(tmp.c_str(), path.c_str()) >= 0;
}
void quit() { sceKernelExitProcess(0); }

// sound: one BGM port at 48 kHz stereo, fed by its own thread
static AudioFill audioFill = nullptr;
static void* audioUser = nullptr;
static volatile bool audioRun = false;
static int audioPort = -1;
static int audioThread(SceSize, void*) {
  static int16_t buf[2][512 * 2];
  int k = 0;
  while (audioRun) {
    audioFill(buf[k], 512, audioUser);
    sceAudioOutOutput(audioPort, buf[k]);
    k ^= 1;
  }
  return 0;
}
bool audioStart(AudioFill fill, void* user) {
  audioFill = fill; audioUser = user;
  audioPort = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, 512, 48000, SCE_AUDIO_OUT_MODE_STEREO);
  if (audioPort < 0) { log("audio: no port (0x%08x)", audioPort); return false; }
  int vol[2] = {SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB};
  sceAudioOutSetVolume(audioPort, (SceAudioOutChannelFlag)(SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH), vol);
  audioRun = true;
  SceUID th = sceKernelCreateThread("tinheart_audio", audioThread, 0x10000100, 0x10000, 0, 0x20000, nullptr);  // its own core (user core 1)
  if (th < 0) { log("audio: no thread (0x%08x)", th); audioRun = false; return false; }
  sceKernelStartThread(th, 0, nullptr);
  return true;
}
void audioStop() { audioRun = false; }
bool audioThreaded() { return audioRun; }
void audioSink(const int16_t*, int) {}

void log(const char* fmt, ...) {
  char buf[512];
  va_list a;
  va_start(a, fmt);
  vsnprintf(buf, sizeof buf, fmt, a);
  va_end(a);
  sceClibPrintf("[tinheart] %s\n", buf);
  FILE* f = fopen("ux0:data/tinheart/log.txt", "a");
  if (f) { fprintf(f, "%s\n", buf); fclose(f); }
}

unsigned screenFramebuffer() { return 0; }
bool nextScriptStep(Script&) { return false; }
void screenshot(const std::string&) {}
void queuePress(uint32_t) {}
}  // namespace plat
#endif
