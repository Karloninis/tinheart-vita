// Menus (ui/menu.ts, ui/extras.ts): the title, panels (pause, options, how to play...), the 6 AM screen and GAME OVER,
// laid out like the browser game's. Up/down picks, cross presses, circle goes back (the screen's BACK / RESUME /
// MENU), left/right changes a row's value; a tap on the touch screen presses a button too.
#pragma once
#include "platform.h"
#include "ui.h"
#include <functional>
#include <string>
#include <vector>

enum ItemKind { IK_BUTTON, IK_ROW, IK_LIST };
struct MenuItem {
  std::string label;
  std::function<void()> on;
  bool disabled = false;
  ItemKind kind = IK_BUTTON;
  std::function<std::string()> value;  // IK_ROW: the value shown between the arrows
  std::function<void(int)> adjust;     // IK_ROW: left / right
  std::string sub;                     // a smaller line under the label (custom night rows)
  V3 color{-1, -1, -1};                // IK_LIST: its own colour (the heart, the secret paper)
};

enum PanelLayout { PL_NORMAL, PL_ROWBUTTONS, PL_VIEWER, PL_LIST };

class Menus {
 public:
  std::function<void()> onPress;  // every button press (the click)
  void hide() { kind = MK_NONE; items.clear(); body = nullptr; onSelect = nullptr; }
  bool open() const { return kind != MK_NONE; }
  bool isTitle() const { return kind == MK_TITLE; }
  // the title: logo, buttons down the left, footer and version
  void title(const std::vector<MenuItem>& items, int stars, const std::string& foot, const std::string& version);
  // a panel: title, subtitle, rows / a list / buttons; body draws anything else (in the 4:3 area)
  void panel(const std::string& title, const std::string& sub, const std::vector<MenuItem>& items, std::function<void(Ui&)> body = nullptr,
             PanelLayout layout = PL_NORMAL);
  void pause(std::function<void()> resume, std::function<void()> quit, std::function<void()> skip = nullptr);
  // 6 AM: the clock rolls over, the buttons come after 2.6 s (before: something to run first, then the buttons)
  void win(int night, std::function<void()> next, std::function<void()> menu, const std::string& stats,
           std::function<void(std::function<void()>)> before = nullptr);
  void gameOver(int night, std::function<void()> retry, std::function<void()> menu, const std::string& tip);
  void input(const Input& in, float tapX, float tapY);  // tapX < 0: no tap this frame
  void draw(Ui& ui, float dt);
  bool back();  // the circle button: this screen's BACK / RESUME / MENU (false if there's none)
  int selected() const { return sel; }
  void select(int i) { if (i >= 0 && i < (int)items.size()) { sel = i; if (onSelect) onSelect(sel); } }
  std::function<void(int)> onSelect;  // the highlighted item changed (the archive shows that paper)
  float rowsTop = 78 * Ui::U;          // where the rows start (the custom night starts them higher)
  float scroll = 0;                    // a scrolling body (the licences): the d-pad / right stick move it
  bool scrollable = false;
  float scrollMax = 0;

 private:
  enum Kind { MK_NONE, MK_TITLE, MK_PANEL, MK_WIN, MK_LOSE };
  Kind kind = MK_NONE;
  std::vector<MenuItem> items, pending;
  std::vector<float> ix, iy, iw, ih;  // where each item was drawn (for taps)
  std::function<void(Ui&)> body;
  std::string titleText, subText, extra, foot, version;
  int sel = 0, stars = 0;
  PanelLayout layout = PL_NORMAL;
  float t = 0, buttonsAt = -1;
  std::function<void(std::function<void()>)> before;
  void show(Kind k, const std::vector<MenuItem>& list);
  void press(int i);
  void move(int d);
};
