// The guard's office and the café rooms coming alive: office.ts update() and cafe.ts update(), ported.
// Lights, flicker, fan, clock, shutters, blinds, LEDs and buttons, the power-out, the breaker LEDs, tonight's poster
// and the two desk CRTs drawn live at 12 fps (the camera monitor and the screensaver).
#pragma once
#include "scene.h"

struct Flicker {  // office.ts Flicker: steady hum with random dips and occasional bursts
  float next, burst = 0, value = 1, calm, odds;
  Flicker(float calm_ = 0.03f, float odds_ = 1);
  float update(float dt, float t);
};

class Office {
 public:
  static constexpr float DOOR_H = 2.1f, SHUTTER_OPEN_Y = DOOR_H + 0.03f;
  float power = 1;             // the power-out dims this to 0
  bool hallOn[2] = {false, false};
  bool blindsClosed = false;
  float clockHours = 0;        // hours after midnight; < 0 = stopped (the power died)
  void bind(Scene& s);
  void update(float dt, float t);
  void setDoor(int side, bool closed) { sh[side].closed = closed; }
  bool doorClosed(int side) const { return sh[side].closed; }
  void bang(int side, float p = 1) { sh[side].hitT = 0.5f; sh[side].hitAmp = 0.03f * p; }
  // true once the power-out sequence has finished: everything dark, buttons dead
  bool isDead() const { return dead; }
  bool isFailing() const { return dying > 0 || dead; }
  float fanLevel() const { return fanSpeed / 8.5f; }  // the fan winds down in a blackout
  void powerOut();     // lights stutter and die, the shutters roll up, the fan winds down
  void reset();        // back to a fresh night
  bool blindsDown() const { return blindsAmt > 0.97f; }  // fully down (they block the window)
  void setFault(int fault, bool rebooting) { this->fault = fault; this->rebooting = rebooting; }  // breaker LEDs (-1 = all fine)
  void flashWindowFace(float sec = 0.35f) { faceT = sec; }
  void setNight(int n);  // tonight's poster and CRT line (7, the custom night, gets the last ones)

 private:
  struct Shutter {
    Entity* e = nullptr;
    bool closed = false;
    float y = SHUTTER_OPEN_Y, v = 0, hitT = 0, hitAmp = 0, baseX = 0;
    void update(float dt);
  };
  Scene* s = nullptr;
  Shutter sh[2];
  Entity *fan = nullptr, *blinds = nullptr, *hourHand = nullptr, *minHand = nullptr, *secHand = nullptr, *windowFace = nullptr;
  Material *bulbMat = nullptr, *ledMat = nullptr, *leds[3] = {nullptr, nullptr, nullptr}, *hallFix[2] = {nullptr, nullptr};
  Material *btnDoor[2] = {nullptr, nullptr}, *btnLight[2] = {nullptr, nullptr}, *btnBlinds = nullptr, *btnReset = nullptr;
  Light *ambient = nullptr, *bulb = nullptr, *lamp = nullptr, *screen = nullptr, *hall[2] = {nullptr, nullptr};
  struct CafeLight { Light* l; Material* fix; float base; bool flickers; float next, burst; V3 col; };
  std::vector<CafeLight> cafe;
  Flicker bulbFlicker{0.04f, 1}, hallFlicker[2] = {Flicker(0.08f, 2), Flicker(0.08f, 2)};
  float fanSpeed = 8.5f, fanYaw = 0, blindsAmt = 0, handHours = 0, faceT = 0, dying = 0;
  bool dead = false, rebooting = false;
  int fault = -1;
  Material* poster = nullptr;
  // the desk CRTs
  struct Sprite { int w = 0, h = 0, ox = 0, oy = 0; std::vector<uint8_t> px; };
  Sprite logo;
  std::vector<std::pair<std::string, Sprite>> words;
  int crtTex[2] = {-1, -1};
  std::string crtLine;
  float crtT = 0, crtNext = 20, screenTimer = 0;
  uint8_t crtPx[64 * 48 * 4];
  const Sprite* word(const std::string& s) const;
  void drawCamScreen(float t);
  void drawSaverScreen(float t);
  void uploadScreen(int which);
};
