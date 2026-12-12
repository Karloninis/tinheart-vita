// Screen-space UI: the game's VT323 text (assets/vt323.fnt, made by tools/font.py) and filled boxes, drawn crisp on
// top of the post-processed picture, the way the browser game's HTML HUD sits over its canvas.
#pragma once
#include "gl.h"
#include "mathx.h"
#include <string>
#include <vector>

enum FontSize { FS_SMALL = 0, FS_MID = 1, FS_BIG = 2, FS_TINY = 3, FS_LARGE = 4, FS_HUGE = 5 };  // 22, 30, 46, 18, 60, 80 px
enum Align { AL_LEFT = 0, AL_CENTER = 1, AL_RIGHT = 2 };

class Ui {
 public:
  bool init();
  void begin();
  void text(int size, float x, float y, const std::string& s, V3 color, float alpha = 1, int align = AL_LEFT, bool shadow = true);
  float width(int size, const std::string& s) const;
  int px(int size) const { return size >= 0 && size < (int)fonts.size() ? fonts[size].px : 0; }
  // break a string into lines no wider than maxW ("\n" forces a break)
  std::vector<std::string> wrap(int size, const std::string& s, float maxW) const;
  // a box outline (1 px lines of thickness th)
  void frame(float x, float y, float w, float h, float th, V3 color, float alpha = 1);
  // a picture (an RGBA texture) at x, y, w x h
  void image(GLuint tex, float x, float y, float w, float h, float alpha = 1);
  void rect(float x, float y, float w, float h, V3 color, float alpha = 1);
  void end();
  // the 4:3 game area on the 960x544 screen (the HUD is laid out in it, like the browser game's #screen)
  static constexpr float X0 = 120, Y0 = 0, W = 720, H = 544, U = 544.0f / 240.0f;  // U = one browser-game "--u" unit

 private:
  struct Glyph { int x = 0, y = 0, w = 0, h = 0, xoff = 0, yoff = 0, adv = 0; };
  struct Font { int px = 0, line = 0, ascent = 0; std::vector<std::pair<uint32_t, Glyph>> glyphs; const Glyph* find(uint32_t c) const; };
  std::vector<Font> fonts;
  int aw = 0, ah = 0;
  GLuint tex = 0, prog = 0, vbo = 0;
  GLint aPos = -1, aUv = -1, aCol = -1, uTex = -1, uImg = -1;
  std::vector<float> verts;
  struct Seg { GLuint tex; size_t start; bool img; };
  std::vector<Seg> segs;
  void use(GLuint t, bool img) { if (segs.empty() || segs.back().tex != t || segs.back().img != img) segs.push_back({t, verts.size(), img}); }
  void quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, V3 c, float a);
};
