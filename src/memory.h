// The 8-bit memories between nights (memories/engine.ts + memories.ts): a 160x120 picture drawn with rectangles and
// scaled up, top-down rooms, 8x12 people, a typed text box, and each memory written as a script. The browser game
// writes them as async functions; here they're C++20 coroutines, so they read almost line for line the same
// (co_await m.say(...), co_await m.walk(...)). The d-pad or stick moves, cross (or a tap) advances text, a tap walks
// to a spot, START skips.
#pragma once
#include "audio.h"
#include "gl.h"
#include "platform.h"
#include "ui.h"
#include <coroutine>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace mem {
constexpr int W = 160, H = 120;
enum Dir { DOWN, UP, LEFT, RIGHT };
struct Look { const char* hair; const char* dress; const char* skin = nullptr; bool apron = false; const char* cap = nullptr; bool bun = false, coat = false, skates = false; };

struct Ent {
  float x, y;
  Look look;
  Dir dir = DOWN;
  bool visible = true;
  float speed = 26;
  bool walking = false;
  bool glow = false;   // red glowing eyes
  float ghost = 1;     // below 1 they're see-through and waver (the ones who never got to leave)
  float hop = 0;
  bool hasTarget = false;
  float tx = 0, ty = 0;
  Ent(float x_, float y_, const Look& l) : x(x_), y(y_), look(l) {}
};

// the 160x120 picture (a canvas 2D context's fillRect, enough for the memories)
struct Canvas {
  uint8_t px[W * H * 4];
  float r = 0, g = 0, b = 0, a = 1, alpha = 1;  // fillStyle, globalAlpha
  void fill(const char* css);
  void set(float r_, float g_, float b_, float a_) { r = r_; g = g_; b = b_; a = a_; }
  void rect(float x, float y, float w, float h);
};

struct Task;
class Memory;
struct Wait {  // co_await: until test() holds (checked every frame)
  std::function<bool()> test;
  bool await_ready() const { return test(); }
  void await_suspend(std::coroutine_handle<> h);
  void await_resume() const {}
};
struct Task {  // an async function: starts at once, can be awaited
  struct promise_type {
    std::coroutine_handle<> cont;
    bool finished = false;
    Task get_return_object();
    std::suspend_never initial_suspend() noexcept { return {}; }
    struct Final {
      bool await_ready() noexcept { return false; }
      void await_suspend(std::coroutine_handle<promise_type> h) noexcept;
      void await_resume() noexcept {}
    };
    Final final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() { abort(); }
  };
  std::coroutine_handle<promise_type> h;
  bool done() const { return !h || h.promise().finished; }
  bool await_ready() const { return done(); }
  void await_suspend(std::coroutine_handle<> c) { h.promise().cont = c; }
  void await_resume() const {}
};
struct Target { Ent* e = nullptr; float x = 0, y = 0; float X() const { return e ? e->x : x; } float Y() const { return e ? e->y : y; } };
struct Note { int midi; float beats; };

class Memory {
 public:
  static Memory* current;
  std::vector<std::unique_ptr<Ent>> ents;
  Ent* player = nullptr;
  bool control = false, skate = false;
  struct Box { float x0, y0, x1, y1; } bounds{4, 16, W - 4, H - 3};
  std::vector<Box> solids;  // x, y, w, h
  float dark = 0, light = 20;
  struct Light { float x, y, r; };
  std::vector<Light> lights;
  std::function<void(Canvas&, float)> draw, top;
  bool boxTop = false;
  float t = 0;
  // the script API
  Ent* add(Ent* e) { ents.emplace_back(e); return e; }
  Wait say(const std::string& text, const std::string& who = "");
  Task reach(Target target, float r = 8);
  Wait walk(Ent* e, float x, float y, float speed = 0);
  Wait wait(float sec);
  Wait fadeTo(float v, float sec);
  Task title(const std::string& text, const std::string& sub = "", float sec = 2.4f);
  template <class... Ws> Wait all(Ws... ws) {  // every one of them
    std::vector<std::function<bool()>> tests = {ws.test...};
    return Wait{[tests]() { for (auto& f : tests) if (!f()) return false; return true; }};
  }
  void hearts(float x, float y, int n = 6, const char* col = "#ff7aa0");
  void glitch(float sec) { glitchT = sec; }
  float play(const std::vector<Note>& notes, float beat = 0.18f, float vol = 0.1f, int type = 1, float detune = 0);
  // the player
  void start(int night, std::function<void()> done);
  bool running() const { return on; }
  void frame(float dt, const Input& in, float tapX, float tapY);
  void render(Ui& ui);
  void end();
  // engine internals
  std::vector<std::pair<std::function<bool()>, std::coroutine_handle<>>> waits;
  std::vector<std::coroutine_handle<>> frames;  // every coroutine of this memory (destroyed at the end)
  bool autoplay = false;  // test runs: text advances by itself and the player walks to the marker

 private:
  bool on = false, ended = false;
  std::function<void()> onEnd;
  Canvas c;
  GLuint tex = 0;
  bool hasMarker = false;
  Target marker;
  float fade = 1, fadeTarget = 1, fadeSpeed = 1, glitchT = 0;
  struct Part { float x, y, vy, life; const char* col; };
  std::vector<Part> parts;
  struct Typing { bool on = false; std::string full, who; float shown = 0; } typing;
  std::string titleText, titleSub;
  bool titleOn = false;
  float vx = 0, vy = 0;
  bool hasGoal = false;
  float gx = 0, gy = 0, stuckT = 0;
  uint32_t held = 0;
  float lx = 0, ly = 0;
  Task script;
  bool finishing = false;  // the script is over: fading out (the room is kept as the last picture of it, since the
                           // script's own variables that draw() reads are gone once it returns)
  uint8_t bg[W * H * 4];
  float autoT = 0;
  // the picture goes up 4x with nearest neighbours, then the GPU scales that to 720x544 smoothly: crisp, even pixels
  // (straight nearest at 4.5x would make every other column wider)
  std::vector<uint32_t> big;
  uint32_t lastSum = 0;
  void advance();
  size_t letters() const;
  bool blocked(float x, float y) const;
  void update(float dt);
  void paint();
  void reset();
};
}  // namespace mem
