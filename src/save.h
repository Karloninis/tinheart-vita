// Progress + settings (game/save.ts), kept in ux0:data/tinheart/save.txt as plain "key=value" lines.
#pragma once
#include <string>
#include <vector>

struct Settings { float volume = 0.8f; int wobble = 2; bool dither = true; int affine = 1; int fps = 0; };  // fps: 0 off, 1 the frame rate, 2 also where the time goes
struct Save {
  int night = 1;
  bool beat5 = false, beat6 = false, beatCustom = false, beatMax = false;
  std::vector<int> lore, memories;    // clippings found (CLIPPINGS indices) and 8-bit memories seen (by night)
  std::vector<std::string> challenges;  // custom-night challenges beaten (by name)
  bool heart = false, trueEnd = false, walter = false;
  int loreV = 2;
  Settings settings;
};
Save loadSave();
void writeSave(const Save& s);
template <class T> bool has(const std::vector<T>& v, const T& x) { for (auto& e : v) if (e == x) return true; return false; }
