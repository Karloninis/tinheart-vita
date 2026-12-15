// The game (main.ts): title -> night card -> the night (Dean's voicemail on nights 1-6) -> 6 AM or a jumpscare.
// Owns the café, the cast, the AI, the night clock and power, faults, the HUD and the menus, and maps the Vita's
// controls onto the browser game's actions:
//   office: L / R shutters · square / circle hall lights · cross blinds · triangle the camera tablet · d-pad up RESET
//   tablet: left / right (or the stick, or a tap on the map) changes camera · cross plays the jingle there · the office
//           buttons still work (they drop the tablet first) · START pauses · SELECT mutes Dean's voicemail
#pragma once
#include "ai.h"
#include "audio.h"
#include "cams.h"
#include "cast.h"
#include "hud.h"
#include "life.h"
#include "lore.h"
#include "memory.h"
#include "menu.h"
#include "mover.h"
#include "night.h"
#include "office.h"
#include "platform.h"
#include "render.h"
#include "save.h"
#include "scene.h"
#include "ui.h"
#include "view.h"
#include "walter.h"
#include <memory>

class Game {
 public:
  bool init();
  void frame(float dt, const Input& in);
  void command(const std::string& k, const std::string& v);  // test scripts
  // the parts (public for the test harness)
  Scene scene;
  Renderer gfx;
  Ui ui;
  Office office;
  OfficeView view;
  CamSystem cams;
  Cast cast;
  Mover mover;
  CamLife life;
  GameHud hud;
  CamMapUI camUI;
  CallBox callBox;
  IntroCard card;
  Menus menus;
  Lore lore;
  ClipCard clipCard;
  Splash splash;
  Save save;
  std::string refChar;  // test build: one animatronic in the reference framing
  bool dbgOn = false;   // test build: look through this camera (like the browser game's __debugCam)
  bool aiFrozen = false;  // test build: the cast stay where place= puts them (freeze=1)
  CameraView dbgCam;
  double perfSwap = 0;  // ms the last frame waited in the swap (main.cpp times it; the FPS counter shows it)
  bool loaded = false;  // (1.0.5) false while the start-up screens are up and the game is still loading (loadStep)

 private:
  enum GState { G_MENU, G_NIGHT, G_END, G_PAUSED, G_SECRET };
  GState state = G_MENU;
  // (1.0.5) loading in steps behind the start-up screens, a pixel clock in the corner while it goes
  int loadPhase = 0, loadSub = 0;
  double loadStart = 0;
  float loadedT = 0;  // since loading finished (the clock fades out)
  std::vector<uint8_t> sceneData;
  bool loadStep();
  void drawLoadClock(Ui& ui, float alpha);
  // the controls picture (the start-up screens, How to Play > CONTROLS)
  GLuint controlsTex = 0;
  bool controlsOpen = false;
  void openControls();
  void drawControls(Ui& ui);
  int nightNo = 1;
  int customLevels[A_COUNT] = {10, 10, 10, 10};
  Night night;
  std::unique_ptr<Director> director;
  Faults faults;
  NightFeatures feat;
  Character* chars[A_COUNT] = {};
  bool castReady = false;
  AgentEvents events;
  float t = 0, paCD = 0, scareT = 60, humT = 0, holdT = 0, overT = -1, heartTuneT = -1;
  int saves = 0;
  bool heartHeld = false, endShown = false;
  struct Finale { bool on = false; float t = 0, at = 0; int stage = 0; } finale;
  struct Jump { bool on = false; AgentId id = A_PARFAIT; float t = 0; bool preview = false; std::function<void()> done; } jump;
  std::string deathTip;
  std::string placed[A_COUNT];
  Room standRoom[A_COUNT];
  int standSpot[A_COUNT];
  // Dean's voicemail
  struct VmLine { float start, end; std::string text; };
  struct Voicemail { std::string key, file; float duration = 0; std::vector<VmLine> lines; };
  std::vector<Voicemail> voicemails;
  struct Call { bool on = false; const Voicemail* vm = nullptr; float t = 0; bool started = false; VoicePlayer* player = nullptr; } call;
  // the rare secret (walter.h): Walter at table four on CAM 2, then across your desk; if he looks up, the crash
  WalterEvent walterEv;
  Ghost walter;
  struct Crash { bool on = false; float t = 0; bool voiced = false; } crash;
  void updateWalter(float dt);
  void walterCue(WalterCue c);
  void summonWalter();
  void startCrash();
  void updateCrash(float dt);
  float callT = -1;
  // Extras > The Cast: who is on the stage, turning slowly (-1 = nobody there: the title camera; 4 = Walter; 5 = empty)
  int viewer = -1;
  float viewerYaw = 0;
  CardImage archiveCard;
  // the 8-bit memories between nights (over everything; the 3D waits meanwhile)
  mem::Memory memory;
  std::vector<std::string> licenceLines;
  // input
  bool touchWas = false, touchMoved = false;
  float touchX0 = 0, touchY0 = 0, tapX = -1, tapY = -1;
  int stickArm = 0;
  void taps(const Input& in);
  float fpsT = 0, fps = 0;
  // the FPS counter's second line: where a frame's milliseconds go (game logic, cast animation, 3D scene, post pass,
  // UI, waiting in the swap), averaged over the same two seconds as the fps
  double perfT0 = 0, perfAcc[6] = {0, 0, 0, 0, 0, 0}, perfShow[6] = {0, 0, 0, 0, 0, 0};
  float worstDt = 0, worstShow = 0;  // the longest frame in those two seconds (a hitch shows here, not in the fps)
  // the cast's animation runs on the helper thread (plat::workerStart) while the main thread draws the café; the
  // renderer waits for it just before drawing the cast (Renderer::beforeCast), and frame() before it returns
  std::vector<std::pair<Character*, float>> animJobs;
  bool animBusy = false;
  double animMs = 0;  // how long the last batch took (on the helper thread)
  static void runAnim(void* game);
  void finishAnim();
  unsigned animFrame = 0;
  int fpsN = 0;

  const Voicemail* voicemailFor(const std::string& key) const;
  void showTitle();
  void startNight(int n);
  bool live() const;
  bool canAct() const;
  void dropTablet();
  void toggleCams();
  bool dead(int kind);
  void toggleDoor(int side);
  void toggleLight(int side);
  void toggleBlinds();
  void pressReset();
  void playPA();
  void selectCam(int i);
  void updateFaults(float dt);
  void updateScares(float dt);
  void updateCall(float dt);
  void stopCall();
  std::string tipFor(AgentId id) const;
  void startJump(AgentId id);
  void updateJump(float dt);
  void winNight();
  int pickClip(float tapX, float tapY);
  void collect(int i);
  bool pauseGame();
  void freeSpot(AgentId id, Room room, int want, int& spot, float& ox, float& oz) const;
  void syncCast(float dt, Room watched);
  void handleInput(const Input& in);
  void render(float dt);
  void applySettings();
  // menus (game_menus.cpp)
  int starCount() const;
  bool star(int i) const;
  void openOptions();
  void confirmErase();
  void confirmNewGame();
  void eraseSave();
  void openHowTo();
  void openCredits();
  void openLicences();
  void openCustom();
  void extrasMain();
  void extrasCast(int i);
  void extrasJumps();
  void extrasVoices();
  void extrasArchive(int sel);
  void extrasMemories();
  void previewJump(AgentId id, std::function<void()> done);
  void playVoicemail(const std::string& key);
  void showMemory(int night, std::function<void()> done);
  std::string resetHint() const { return "press \xe2\x96\xb2 RESET on the breaker box"; }
};
