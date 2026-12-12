// What the game needs from the machine: a GL context on a 960x544 screen, pads/touch, time and files.
// platform_vita.cpp runs on the console; platform_desktop.cpp is a headless test build (Mesa GLES2, scripted input,
// PNG screenshots) used to check frames against the browser game.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

enum Btn : uint32_t {
  B_UP = 1, B_DOWN = 2, B_LEFT = 4, B_RIGHT = 8, B_CROSS = 16, B_CIRCLE = 32, B_SQUARE = 64, B_TRIANGLE = 128,
  B_L = 256, B_R = 512, B_START = 1024, B_SELECT = 2048,
};

struct Input {
  float lx = 0, ly = 0, rx = 0, ry = 0;  // sticks, -1..1 (y down = +)
  uint32_t held = 0, pressed = 0;
  int touches = 0;                        // front touch: 0..2 points, in screen pixels (960x544)
  float tx[2] = {0, 0}, ty[2] = {0, 0};
};

namespace plat {
constexpr int SCREEN_W = 960, SCREEN_H = 544;
bool init(int argc, char** argv);
void shutdown();
bool running();
void poll(Input& in);
void present();
double now();
std::vector<uint8_t> readFile(const std::string& rel);  // relative to the app's data folder
std::vector<uint8_t> readSave();                        // ux0:data/tinheart/save.txt (empty if none)
bool writeSave(const std::vector<uint8_t>& data);       // written to a temp file, then swapped in
void quit();                                            // leave the app (QUIT on the title)
// (1.0.5) a cache folder (ux0:data/tinheart/cache) for compiled shaders. cachePrepare (at the start of loading) empties it
// when the build changed, or when the last start never reached cacheDone (it crashed while loading: maybe a bad file);
// readCache gives an empty vector for a missing file; writeCache goes through a temp file
void cachePrepare(const std::string& build);
void cacheDone();
std::vector<uint8_t> readCache(const std::string& name);
bool writeCache(const std::string& name, const void* data, size_t n);
// sound out: the Vita runs fill() on its own audio thread (48 kHz stereo 16-bit); the test build has none
// (audioStart returns false and the game mixes in its loop, handing the samples to audioSink: --wav saves them)
typedef void (*AudioFill)(int16_t* buf, int frames, void* user);
bool audioStart(AudioFill fill, void* user);
void audioStop();
bool audioThreaded();
void audioSink(const int16_t* buf, int frames);
void log(const char* fmt, ...);
unsigned screenFramebuffer();  // what "the screen" is to GL (0 on the Vita)
// one helper thread (on the Vita, the third CPU core: the main thread has the first, the audio the second):
// workerStart(fn, arg) runs fn(arg) there while the caller carries on; workerWait() returns once it has finished.
// The desktop test build runs fn on the spot (TINHEART_THREADS=1: on a real thread, to check with -fsanitize=thread).
void workerStart(void (*fn)(void*), void* arg);
void workerWait();
// desktop test build only (no-ops on the Vita)
// one step of a test script: things to do on its first frame, how many frames to run, the screenshot to take after.
// cam: -2 keep, -1 down, n = CAM n+1; ch: show one animatronic in the reference framing; press/hold: buttons;
// cmds: anything else (key, value), handed to the game (night=3, skip=20, ai=0,5,0,0, ...)
struct Script {
  float yaw = 0; bool hasYaw = false; int cam = -2; uint32_t press = 0, hold = 0; std::string ch; int frames = 0; std::string shot;
  std::vector<std::pair<std::string, std::string>> cmds;
  float tapX = -1, tapY = -1;
  bool early = false;  // early=1: runs while the game is still loading
};
bool nextScriptStep(Script& out);
void screenshot(const std::string& path);
void queuePress(uint32_t buttons);
}  // namespace plat
