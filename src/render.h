// The PS1 pipeline from the browser game (psx/pipeline.ts, psx/material.ts), rebuilt for the Vita:
//   scene -> low-res target (360x272, nearest) with Gouraud lighting, vertex snapping, affine textures and fog,
//   then the post pass (at 360x272, each pixel 2x2 on screen): 15-bit colour with a 4x4 ordered dither, vignette,
//   grain, and for the camera feeds static, the rolling bar, chroma split and CRT warp (a lighter build of the pass
//   without those does the office); then a blit to the screen (720x544, centred) adds the scanlines, flash and fade.
#pragma once
#include "scene.h"
#include "cast.h"

struct PostFx {
  float vignette = 0.45f, grain = 0.05f, scan = 0, staticAmt = 0, roll = 0, chroma = 0, jitter = 0, warp = 0, fade = 0, flash = 0;
  V3 tint{1, 1, 1}, flashColor{1, 1, 1};
};

struct Psx {  // the shared PSX settings (psx.ts PSX): defaults are the game's defaults
  float snapX = 160, snapY = 120;  // vertex snap grid (wobble "heavy")
  float levels = 32, dither = 1, affine = 0.6f;
};

struct CameraView { M4 world; float fov = 66, nearZ = 0.05f, farZ = 40; };

class Renderer {
 public:
  static constexpr int LOW_W = 360, LOW_H = 272;  // 4:3-ish, exactly half the Vita screen's height
  static constexpr int OUT_W = 720, OUT_H = 544;
  PostFx fx;
  Psx psx;
  float power = 1;  // scales the baked café lights that never flicker
  Cast* cast = nullptr;  // drawn after the building
  CastRenderer castR;
  bool init();
  static constexpr int INIT_STEPS = 7;  // the shader programs one at a time, then buffers and targets
  void initStep(int i);
  // camFeed: render at half resolution (the CCTV look)
  void render(Scene& s, const CameraView& cam, float time, bool camFeed = false);
  int drawsLastFrame = 0;
  bool broken = false;
  bool progsOk = true;  // a shader didn't compile: the screen shows magenta (details in log.txt)
  // could the last frame's camera see a character standing here (a roomy box round her feet)? Game::frame animates
  // the ones it couldn't less often
  bool sawLast(const V3& foot) const;
  double msScene = 0, msPost = 0;  // CPU time of the last render() (the FPS counter's breakdown)
  std::function<void()> beforeCast;  // called just before the cast is drawn (the game finishes their animation there)
  // The office is a closed room: from a camera inside it, the rest of the café only shows through the two doorways
  // and the window. setupOffice() takes their places from the shutters and the blinds; then, whenever the camera is in
  // there, parts and animatronics outside the room whose screen box misses all three openings aren't drawn.
  void setupOffice(Scene& s);
  // which batch a baked part joins (Scene::batchStatic): the office's own parts together, the rest by a grid of
  // CELL-metre squares, so batches still get culled by the view and by the office walls
  static constexpr float BATCH_CELL = 8.0f;
  int batchRegion(const V3& lo, const V3& hi) const;

 private:
  struct Prog {
    GLuint id = 0;
    GLint aPos, aNrm, aUv, aCol, aWa, aWb, aWc;
    GLint uMvp, uMv, uModel, uAmbient, uCh[9], uSteady, uSnap, uFog, uLit, uBias, uTwo, uLP[4], uLC[4];
    GLint uTex, uColor, uEmissive, uAffine, uAlphaTest, uFogColor, uFogOn;
  };
  Prog baked, live;
  struct PostProg {
    GLuint id = 0;
    GLint aPos = -1, tScene = -1, uLow = -1, uOut = -1, uTime = -1, uVig = -1, uGrain = -1, uScan = -1, uStatic = -1, uRoll = -1,
          uChroma = -1, uJitter = -1, uWarp = -1, uFade = -1, uFlash = -1, uTint = -1, uFlashCol = -1, uLevels = -1, uDither = -1;
  };
  // the post pass comes in two: the full one (camera feeds, the title) and a lite one for when the feed effects are all
  // off (the office): one texture fetch, no warp, jitter, chroma split, static, rolling bar or scanlines; same picture
  PostProg postFull, postLite;
  void locatePost(PostProg& q);
  GLuint blit = 0, postFbo = 0, postTex = 0;  // the post pass draws into postTex (half size), the blit scales it up
  GLint bPos = -1, bPost = -1, bOut = -1, bWarp = -1, bScan = -1, bFlash = -1, bFade = -1, bFlashCol = -1;
  GLuint quad = 0, white = 0;
  GLuint fbo[2] = {0, 0}, fboTex[2] = {0, 0}, fboDepth[2] = {0, 0};
  M4 lastVP;
  bool hasLastVP = false;
  struct Cell {
    bool ready = false;
    V3 inLo, inHi;  // a camera in here is in the office
    V3 lo, hi;      // anything touching this is (part of) the office
    std::vector<std::array<V3, 4>> openings;
  } office;
  bool inOffice = false, lastInOffice = false;  // the camera of this render / of the last one is in the office
  int openingRects(const M4& vp, float q[][4]) const;  // the openings' screen rectangles (the ones on screen)
  bool officeSees(const M4& vp, const V3& lo, const V3& hi, const float (*q)[4], int nq) const;  // a box, through them?
  bool makeProg(Prog& p, bool liveLighting);
  void drawScene(Scene& s, const CameraView& cam, int w, int h);
};
