#include "menu.h"
#include "hud.h"
#include <cmath>
#include <cstdio>

namespace {
const float U = Ui::U, X0 = Ui::X0, W = Ui::W, H = Ui::H;
float lineH(const Ui& ui, int size) { return (float)ui.px(size) + 2; }
// text with extra space between the letters (CSS letter-spacing)
void spaced(Ui& ui, int size, float x, float y, const std::string& s, V3 c, float gap) {
  for (size_t i = 0; i < s.size();) {
    size_t n = 1;
    unsigned char ch = s[i];
    if (ch >= 0xC0) n = ch >= 0xF0 ? 4 : ch >= 0xE0 ? 3 : 2;
    std::string g = s.substr(i, n);
    ui.text(size, x, y, g, c);
    x += ui.width(size, g) + gap;
    i += n;
  }
}
bool heldUp = false, heldDown = false;
float stickY = 0;
}  // namespace

void Menus::show(Kind k, const std::vector<MenuItem>& list) {
  kind = k; items = list; t = 0; buttonsAt = -1; before = nullptr; body = nullptr; layout = PL_NORMAL; extra.clear();
  onSelect = nullptr; scroll = 0; scrollable = false; scrollMax = 0; rowsTop = 78 * U;
  sel = 0;
  while (sel < (int)items.size() && items[sel].disabled) sel++;
  if (sel >= (int)items.size()) sel = 0;
}

void Menus::title(const std::vector<MenuItem>& list, int st, const std::string& f, const std::string& ver) {
  show(MK_TITLE, list);
  stars = st; foot = f; version = ver;
}

void Menus::panel(const std::string& ti, const std::string& sub, const std::vector<MenuItem>& list, std::function<void(Ui&)> b, PanelLayout l) {
  show(MK_PANEL, list);
  titleText = ti; subText = sub; body = b; layout = l;
}

void Menus::pause(std::function<void()> resume, std::function<void()> quit, std::function<void()> skip) {
  std::vector<MenuItem> it = {{"RESUME", resume}};
  if (skip) it.push_back({"SKIP NIGHT (karlo mode)", skip});
  it.push_back({"QUIT TO MENU", quit});
  panel("PAUSED", "", it);
}

void Menus::win(int night, std::function<void()> next, std::function<void()> menu, const std::string& stats,
                std::function<void(std::function<void()>)> b) {
  pending.clear();
  if (next) pending.push_back({"NEXT NIGHT", next});
  pending.push_back({"MENU", menu});
  show(MK_WIN, {});
  char s[32];
  snprintf(s, sizeof s, "Night %d complete", night);
  subText = s; extra = stats; buttonsAt = 2.6f; before = b;
}

void Menus::gameOver(int night, std::function<void()> retry, std::function<void()> menu, const std::string& tip) {
  show(MK_LOSE, {{"TRY AGAIN", retry}, {"MENU", menu}});
  char s[32];
  snprintf(s, sizeof s, "Night %d", night);
  subText = s; extra = tip;
}

void Menus::press(int i) {
  if (i < 0 || i >= (int)items.size() || items[i].disabled) return;
  if (sel != i) { sel = i; if (onSelect) onSelect(sel); }
  if (!items[i].on) return;
  if (onPress) onPress();
  auto f = items[i].on;  // the handler may replace this menu
  f();
}

void Menus::move(int d) {
  int n = (int)items.size();
  if (!n) return;
  for (int k = 1; k <= n; k++) {
    int j = ((sel + d * k) % n + n) % n;
    if (!items[j].disabled) { sel = j; if (onSelect) onSelect(sel); return; }
  }
}

bool Menus::back() {
  if (kind == MK_NONE) return false;
  for (const char* want : {"BACK", "RESUME", "MENU", "QUIT TO MENU"})
    for (size_t i = 0; i < items.size(); i++)
      if (items[i].label == want && !items[i].disabled) { press((int)i); return true; }
  return false;
}

void Menus::input(const Input& in, float tapX, float tapY) {
  heldUp = in.held & B_UP; heldDown = in.held & B_DOWN; stickY = in.ry;
  if (kind == MK_NONE || items.empty()) return;
  bool rowSel = sel < (int)items.size() && items[sel].kind == IK_ROW && items[sel].adjust;
  bool sideways = layout == PL_ROWBUTTONS || layout == PL_VIEWER;
  if (!scrollable) {
    if (in.pressed & B_UP) move(-1);
    if (in.pressed & B_DOWN) move(1);
  }
  if (rowSel) {
    if (in.pressed & B_LEFT) { if (onPress) onPress(); items[sel].adjust(-1); }
    if (in.pressed & B_RIGHT) { if (onPress) onPress(); items[sel].adjust(1); }
  } else if (sideways || scrollable) {
    if (in.pressed & B_LEFT) move(-1);
    if (in.pressed & B_RIGHT) move(1);
  }
  if (in.pressed & B_CROSS) { press(sel); return; }
  if (in.pressed & B_CIRCLE) { back(); return; }
  if (tapX >= 0) {
    for (size_t i = 0; i < ix.size() && i < items.size(); i++) {
      if (tapX < ix[i] - 8 || tapX > ix[i] + iw[i] + 8 || tapY < iy[i] - 4 || tapY > iy[i] + ih[i] + 4) continue;
      const MenuItem& it = items[i];
      if (it.kind == IK_ROW && it.adjust) {
        // a row: its arrows step the value, the label picks it
        sel = (int)i;
        float right = ix[i] + iw[i];
        if (tapX > right - 50) { if (onPress) onPress(); items[i].adjust(1); }
        else if (tapX > right - 200) { if (onPress) onPress(); items[i].adjust(-1); }
        return;
      }
      press((int)i);
      return;
    }
  }
}

void Menus::draw(Ui& ui, float dt) {
  if (kind == MK_NONE) return;
  t += dt;
  if (buttonsAt >= 0 && t >= buttonsAt) {
    buttonsAt = -1;
    if (before) {
      auto b = before;
      before = nullptr;
      b([this]() { if (kind == MK_WIN) { items = pending; sel = 0; } });
    } else { items = pending; sel = 0; }
  }
  if (scrollable) {
    float v = (heldDown ? 1 : 0) - (heldUp ? 1 : 0) + stickY;
    scroll = std::fmax(0.0f, std::fmin(scrollMax, scroll + v * 420 * dt));
  }
  const V3 cream = rgb(0xe8e2d0), pink = rgb(0xf4a6bb);
  // the layer's background
  if (kind == MK_TITLE) {
    // radial-gradient(ellipse at center, rgba(0,0,0,.25), rgba(0,0,0,.75)): rings from the middle out
    ui.rect(X0, 0, W, H, V3(0, 0, 0), 0.25f);
    for (int i = 0; i < 10; i++) {
      float f = i / 10.0f, a = 0.07f;
      float mx = (W / 2) * (1 - f), my = (H / 2) * (1 - f);
      float cx = X0 + W / 2, cy = H / 2;
      ui.rect(X0, 0, W, cy - my, V3(0, 0, 0), a * f);
      ui.rect(X0, cy + my, W, H - (cy + my), V3(0, 0, 0), a * f);
      ui.rect(X0, cy - my, cx - mx - X0, 2 * my, V3(0, 0, 0), a * f);
      ui.rect(cx + mx, cy - my, X0 + W - (cx + mx), 2 * my, V3(0, 0, 0), a * f);
    }
  } else if (kind == MK_LOSE) ui.rect(X0, 0, W, H, rgb(0x0a0000), 0.55f);
  else if (kind == MK_PANEL && layout == PL_VIEWER) {
    // linear-gradient(to right, .88 at 0%, .55 at 45%, 0 at 70%)
    const int N = 28;
    for (int i = 0; i < N; i++) {
      float f0 = (float)i / N, f = (i + 0.5f) / N;
      float a = f < 0.45f ? 0.88f + (0.55f - 0.88f) * f / 0.45f : f < 0.7f ? 0.55f * (1 - (f - 0.45f) / 0.25f) : 0;
      if (a > 0) ui.rect(X0 + f0 * W, 0, W / N + 1, H, rgb(0x040308), a);
    }
  } else ui.rect(X0, 0, W, H, rgb(0x040308), 0.86f);

  ix.assign(items.size(), 0); iy.assign(items.size(), 0); iw.assign(items.size(), 0); ih.assign(items.size(), 30);
  auto button = [&](size_t i, float x, float y, int size, bool center) {
    const MenuItem& it = items[i];
    bool on = (int)i == sel && !it.disabled;
    float w = ui.width(size, "  " + it.label);
    float bx = center ? x - w / 2 : x;
    V3 c = it.disabled ? rgb(0x6a6458) : on ? V3(1, 1, 1) : cream;
    if (on) ui.text(size, bx, y, "> ", pink);
    ui.text(size, bx + ui.width(size, "  "), y, it.label, c);
    ix[i] = bx; iy[i] = y; iw[i] = w; ih[i] = (float)ui.px(size);
  };
  auto bottomButtons = [&](float bottomU) {
    std::vector<size_t> b;
    for (size_t i = 0; i < items.size(); i++) if (items[i].kind == IK_BUTTON) b.push_back(i);
    if (b.empty()) return;
    if (layout == PL_ROWBUTTONS || layout == PL_VIEWER) {
      float gap = (layout == PL_VIEWER ? 6 : 18) * U, total = -gap;
      for (size_t i : b) total += ui.width(FS_MID, "  " + items[i].label) + gap;
      float x = layout == PL_VIEWER ? X0 + 20 * U : X0 + (W - total) / 2;
      float y = H - (layout == PL_VIEWER ? 22 : 8) * U - 30;
      for (size_t i : b) { button(i, x, y, FS_MID, false); x += ui.width(FS_MID, "  " + items[i].label) + gap; }
    } else {
      bool compact = b.size() > 7;
      int size = compact ? FS_SMALL : FS_MID;
      float step = compact ? 25.0f : 34.0f;
      float y = H - bottomU * U - (compact ? 24 : 30) - (b.size() - 1) * step;
      for (size_t k = 0; k < b.size(); k++) button(b[k], X0 + W / 2, y + k * step, size, true);
    }
  };

  if (kind == MK_TITLE) {
    float lx = X0 + 22 * U;
    spaced(ui, FS_MID, lx, 24 * U, "CAF\xc3\x89", pink, 3 * U);
    ui.text(FS_HUGE, lx, 24 * U + 30, "TIN HEART", rgb(0xffe6ec));
    float ty = 24 * U + 30 + 78;
    ui.text(FS_MID, lx, ty, "closing time", rgb(0xc9a14a));
    if (stars > 0) {
      std::string s;
      for (int i = 0; i < stars; i++) s += "\xe2\x98\x85";
      spaced(ui, FS_MID, lx + ui.width(FS_MID, "closing time") + 4 * U, ty, s, rgb(0xffd84a), 2 * U);
    }
    bool compact = items.size() > 7;
    int size = compact ? FS_SMALL : FS_MID;
    float step = compact ? 26.0f : 34.0f;
    for (size_t i = 0; i < items.size(); i++) button(i, lx, 100 * U + i * step, size, false);
    auto lines = ui.wrap(FS_TINY, foot, W - 70 * U);
    for (size_t i = 0; i < lines.size(); i++) ui.text(FS_TINY, lx, H - 10 * U - 18 - (lines.size() - 1 - i) * 20, lines[i], rgb(0x9a9280));
    ui.text(FS_TINY, X0 + W - 10 * U, H - 10 * U - 18, version, rgb(0x6e675a), 1, AL_RIGHT);
  } else if (kind == MK_PANEL) {
    if (layout != PL_VIEWER) {
      ui.text(FS_LARGE, X0 + W / 2, 22 * U, titleText, rgb(0xffe6ec), 1, AL_CENTER);
      if (!subText.empty()) {
        auto lines = ui.wrap(FS_SMALL, subText, W - 40);
        for (size_t i = 0; i < lines.size(); i++) ui.text(FS_SMALL, X0 + W / 2, 46 * U + i * lineH(ui, FS_SMALL), lines[i], rgb(0xc8c0aa), 1, AL_CENTER);
      }
    }
    if (body) body(ui);
    // rows (options, the custom night): label (and a small line), then the value between arrows
    float ry = rowsTop;
    for (size_t i = 0; i < items.size(); i++) {
      if (items[i].kind != IK_ROW) continue;
      const MenuItem& it = items[i];
      bool on = (int)i == sel;
      float x0 = X0 + 40 * U, x1 = X0 + W - 40 * U;
      if (on) ui.text(FS_MID, x0 - ui.width(FS_MID, "> "), ry, "> ", pink);
      ui.text(FS_MID, x0, ry, it.label, it.disabled ? rgb(0x6a6458) : on ? V3(1, 1, 1) : cream);
      if (!it.sub.empty()) ui.text(FS_TINY, x0, ry + 28, it.sub, rgb(0x9a9280));
      if (it.value) {
        std::string v = it.value();
        float vw = std::fmax(ui.width(FS_MID, v), 40 * U);
        ui.text(FS_MID, x1, ry, "\xe2\x96\xb6", pink, 1, AL_RIGHT);
        ui.text(FS_MID, x1 - 24 - vw / 2, ry, v, cream, 1, AL_CENTER);
        ui.text(FS_MID, x1 - 24 - vw - 24, ry, "\xe2\x97\x80", pink);
      }
      ix[i] = x0; iy[i] = ry; iw[i] = x1 - x0; ih[i] = it.sub.empty() ? 30.0f : 48.0f;
      ry += (it.sub.empty() ? 17 : 22) * U;
    }
    // a list (the archive): small lines down the left
    float ly = 48 * U;
    for (size_t i = 0; i < items.size(); i++) {
      if (items[i].kind != IK_LIST) continue;
      const MenuItem& it = items[i];
      bool on = (int)i == sel;
      V3 c = it.disabled ? rgb(0x5a5448) : on ? rgb(0xffd84a) : it.color.x >= 0 ? it.color : cream;
      std::string label = it.label;
      while (ui.width(FS_TINY, label) > 128 * U && label.size() > 4) label = label.substr(0, label.size() - 4) + "\xe2\x80\xa6";
      ui.text(FS_TINY, X0 + 12 * U, ly, label, c);
      ix[i] = X0 + 12 * U; iy[i] = ly; iw[i] = 128 * U; ih[i] = 18;
      ly += 18 + 0.8f * U;
    }
    bottomButtons(22);
  } else if (kind == MK_WIN) {
    // the clock rolls from 5 AM to 6 AM (1.4 s, after 0.5 s, ease-in-out), clipped to one line
    float k = std::fmin(1.0f, std::fmax(0.0f, (t - 0.5f) / 1.4f));
    k = k < 0.5f ? 2 * k * k : 1 - std::pow(-2 * k + 2, 2) / 2;
    float boxY = H * 0.3f, boxH = 34 * U, off = k * boxH;
    for (int i = 0; i < 2; i++) {
      float y = boxY + i * boxH - off;
      float vis = 1 - std::fmin(1.0f, std::fabs(y - boxY) / boxH);
      if (vis > 0.02f) ui.text(FS_HUGE, X0 + W / 2, y, i ? "6 AM" : "5 AM", rgb(0xf2ecd8), vis * vis, AL_CENTER);
    }
    ui.text(FS_SMALL, X0 + W / 2, H * 0.54f, subText, rgb(0xc8c0aa), 1, AL_CENTER);
    if (!extra.empty()) {
      auto lines = ui.wrap(FS_SMALL, extra, W - 40);
      for (size_t i = 0; i < lines.size(); i++) ui.text(FS_SMALL, X0 + W / 2, H * 0.61f + i * lineH(ui, FS_SMALL), lines[i], pink, 1, AL_CENTER);
    }
    bottomButtons(22);
  } else if (kind == MK_LOSE) {
    ui.text(FS_HUGE, X0 + W / 2, H * 0.34f - 10, "GAME OVER", rgb(0xff5a5a), 1, AL_CENTER);
    ui.text(FS_SMALL, X0 + W / 2, H * 0.54f, subText, rgb(0xc8c0aa), 1, AL_CENTER);
    if (!extra.empty()) {
      float bx = X0 + 40 * U, bw = W - 80 * U, pad = 6 * U;
      auto lines = ui.wrap(FS_SMALL, extra, bw - 2 * pad);
      float lh = ui.px(FS_SMALL) * 1.2f, bh = lines.size() * lh + 6 * U, by = H * 0.6f;
      ui.rect(bx, by, bw, bh, rgb(0x080408), 0.7f);
      for (size_t i = 0; i < lines.size(); i++) ui.text(FS_SMALL, X0 + W / 2, by + 3 * U + i * lh, lines[i], pink, 1, AL_CENTER);
    }
    bottomButtons(14);
  }
}
