// The in-game screen layer (ui/gameHud.ts, ui/camMap.ts, the voicemail box and the night card from ui/menu.ts),
// laid out in the game's 4:3 area in its own units (U = one browser-game "--u"), drawn with the Ui.
// The Vita has room either side of the picture, so the camera map sits at the right edge of the screen, half over
// the black border, instead of covering more of the feed. The touch screen can pick cameras, the jingle, the
// camera bar and MUTE CALL, like taps in the browser game.
#pragma once
#include "night.h"
#include "scene.h"
#include "ui.h"
#include <functional>
#include <string>
#include <vector>

V3 rgb(int hex);

class GameHud {
 public:
  void update(const Night& n);
  void message(const std::string& big, const std::string& small = "") { center = big; sub = small; }
  void alert(const std::string& text, float sec = 4) { alertText = text; alertT = sec; good = false; }  // a short warning line
  void toast(const std::string& text, float sec = 5) { alert(text, sec); good = true; }                 // good news, in pink
  void tick(float dt) { if (alertT > 0) { alertT -= dt; if (alertT <= 0) alertText.clear(); } }
  void setVisible(bool v) { visible = v; }
  void heart(bool on) { heartOn = on; }
  bool heartShown() const { return heartOn; }
  void draw(Ui& ui, float t);

 private:
  bool visible = false, heartOn = false, good = false;
  std::string clock = "12 AM", nightLabel = "Night 1", center, sub, alertText;
  int power = 100, usage = 1;
  float alertT = 0;
};

class CamMapUI {
 public:
  struct Info { float paCooldown = 0; bool hasPatience = false; float patience = 0; bool camsDown = false; };
  void init(const Scene& s);
  void flashGlitch() { glitchT = 0.13f; }
  // anim: tablet flip 0..1; viewing: feed showing; cam: current index; barEnabled: the CAMERAS bar is up
  void draw(Ui& ui, float anim, bool viewing, int cam, float t, bool barEnabled, const Info& info, float dt);
  int hitCam(float x, float y) const;   // a touch on the map: camera index, or -1
  bool hitPA(float x, float y) const;
  bool hitBar(float x, float y) const;
  // where the map is (the voicemail box moves left of it while the tablet is up)
  static constexpr float MAP_W = 295, MAP_RIGHT = 952, MAP_BOTTOM = 512;
  static float mapX() { return MAP_RIGHT - MAP_W; }

 private:
  std::vector<std::string> names;
  float glitchT = 0;
  std::vector<uint8_t> face;  // the 80x60 scare face
  float S() const { return MAP_W / 15.4f; }
  float mapH() const { return 16.6f * S(); }
  float mapY() const { return MAP_BOTTOM - mapH(); }
  float wx(float x) const { return mapX() + (x + 7.7f) * S(); }
  float wz(float z) const { return mapY() + (z + 14.7f) * S(); }
  void camCenter(int i, float& cx, float& cz) const;
};

// Dean's voicemail: name tag, the current line typed out as he says it, and MUTE CALL
class CallBox {
 public:
  void show(const std::string& line, float frac) { on = true; text = line; this->frac = frac; between = false; }
  void showBetween() { on = true; between = true; }
  void hide() { on = false; text.clear(); }
  void setTablet(bool t) { tablet = t; }
  void draw(Ui& ui);
  bool hitMute(float x, float y) const { return on && x >= muteX && x <= muteX + muteW && y >= muteY && y <= muteY + muteH; }
  bool visible() const { return on; }

 private:
  bool on = false, between = false, tablet = false;
  std::string text;
  float frac = 0;
  float muteX = 0, muteY = 0, muteW = 0, muteH = 0;
};

// the black card at the start of a night: 12:00 AM, the night, what's new tonight; fades out over 3 s
class IntroCard {
 public:
  void start(const std::string& night, const std::string& tip) { this->night = night; this->tip = tip; t = 0; on = true; }
  void tick(float dt) { if (on) { t += dt; if (t >= 3) on = false; } }
  void draw(Ui& ui);
  void stop() { on = false; }

 private:
  bool on = false;
  float t = 0;
  std::string night, tip;
};

// the start-up screens (ui/splash.ts): the content warning, then the thank-you to the people who made videos of the
// game. Each fades in, holds (counted from when it's fully in), and fades out; any button or a tap skips ahead.
class Splash {
 public:
  bool active = false;
  // (1.0.5) locked: the screens can't be skipped and the last one stays up (the game is still loading)
  bool locked = false;
  GLuint controls = 0;  // the controls picture (its own screen, between the warning and the creators)
  void run(std::function<void()> done);
  void skip();
  void tick(float dt);
  void draw(Ui& ui);

 private:
  int page = -1;
  float t = 0, fadeOut = -1;
  std::function<void()> done;
  void next();
};
