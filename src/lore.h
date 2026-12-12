// The paper trail (office/lore.ts + game/lore.ts): twelve pieces of paper hidden around the building (two more each
// night, missed ones stay where they were) and a secret thirteenth, table four (Walter's hat, Hana's coat, and on Night
// 6 the fifth tin heart), the MISSING flyer and the writing on the walls on the last nights. A paper on a camera feed
// (or on the desk) is taken with a tap on it, or with the d-pad's down when it's in the picture. Its card (rendered
// from the browser game's own card by tools/export/lore.py) then sits at the left while the night goes on.
#pragma once
#include "ai.h"
#include "gl.h"
#include "render.h"
#include "scene.h"
#include "ui.h"
#include <string>
#include <vector>

constexpr int HEART = 100;  // the fifth tin heart: a pickable like the papers, with its own id

struct Clipping { int night = 1; bool secret = false; Room room = R_OFFICE; std::string kind, title; };

class Lore {
 public:
  static constexpr int LAST_PAGE = 10;  // Hana's last page: once it's found, the fifth heart turns up on Night 6
  std::vector<Clipping> clips;
  int mainPapers = 12, secret = 12;
  void bind(Scene& s);
  void walterHat(bool on);  // the hat on table four is there unless he's wearing it
  void setNight(int n, const std::vector<int>& out, bool heart);
  void showHeart(bool on);
  void update(float dt);
  void take(int i);
  std::vector<int> pickables(Room room) const;  // what can be taken in a room (R_OFFICE = the desk)
  int mainFound(const std::vector<int>& found) const;
  std::vector<int> cluesFor(int n, const std::vector<int>& found, float roll) const;
  bool heartOut(int n, const std::vector<int>& found, bool held) const { return n == 6 && has(found, LAST_PAGE) && !held; }
  // which pickable a tap (screen pixels) hits through a camera, or the one down on the d-pad takes (tapX < 0); -1 if none.
  // warp: the camera feed's barrel warp (the tap is unwarped like the browser game's pickClip)
  int pick(const CameraView& cam, Room room, float tapX, float tapY, float warp) const;

 private:
  std::vector<Entity*> clip, hat;
  Entity *heart = nullptr, *mirror = nullptr, *stay = nullptr, *flyer = nullptr;
  std::vector<V3> bmin, bmax;  // each clip's bounds (index 13 = the heart)
  float spin = 0;
  static bool has(const std::vector<int>& v, int x) { for (int e : v) if (e == x) return true; return false; }
  void bounds(const Scene& s, Entity* e, V3& lo, V3& hi);
};

// a paper's card as a texture (assets/cards/clip_<i>.png, heart.png), loaded when it's needed
struct CardImage {
  GLuint tex = 0;
  int w = 0, h = 0, shown = -1;
  void load(int i);
  void free();
  // (1.0.5) the pictures are decoded once (at start-up) and shared: free() only lets go of this one's
  static void preload(int i);
};

// a found paper, readable at the left of the screen for a while (ui/clipCard.ts)
class ClipCard {
 public:
  void show(int i, int found, int total, float sec, bool secretPaper);
  void tick(float dt) { if (t > 0) { t -= dt; if (t <= 0) hide(); } }
  void hide();
  bool open() const { return t > 0; }
  void draw(Ui& ui);
  bool hit(float x, float y) const { return open() && x >= bx && x <= bx + bw && y >= by && y <= by + bh; }

 private:
  float t = 0, bx = 0, by = 0, bw = 0, bh = 0;
  std::string head, foot;
  CardImage img;
};
