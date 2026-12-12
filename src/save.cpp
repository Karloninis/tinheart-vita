#include "save.h"
#include "platform.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace {
std::vector<int> ints(const std::string& v) {
  std::vector<int> out;
  std::stringstream ss(v);
  std::string tok;
  while (std::getline(ss, tok, ',')) if (!tok.empty()) out.push_back(atoi(tok.c_str()));
  return out;
}
std::vector<std::string> strs(const std::string& v) {
  std::vector<std::string> out;
  std::stringstream ss(v);
  std::string tok;
  while (std::getline(ss, tok, ',')) if (!tok.empty()) out.push_back(tok);
  return out;
}
template <class T> std::string join(const std::vector<T>& v) {
  std::stringstream ss;
  for (size_t i = 0; i < v.size(); i++) ss << (i ? "," : "") << v[i];
  return ss.str();
}
}  // namespace

Save loadSave() {
  Save s;
  std::vector<uint8_t> d = plat::readSave();
  if (d.empty()) return s;
  std::stringstream in(std::string(d.begin(), d.end()));
  std::string line;
  while (std::getline(in, line)) {
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    bool b = v == "1";
    if (k == "night") s.night = std::max(1, std::min(5, atoi(v.c_str())));
    else if (k == "beat5") s.beat5 = b;
    else if (k == "beat6") s.beat6 = b;
    else if (k == "beatCustom") s.beatCustom = b;
    else if (k == "beatMax") s.beatMax = b;
    else if (k == "lore") s.lore = ints(v);
    else if (k == "memories") s.memories = ints(v);
    else if (k == "challenges") s.challenges = strs(v);
    else if (k == "heart") s.heart = b;
    else if (k == "trueEnd") s.trueEnd = b;
    else if (k == "walter") s.walter = b;
    else if (k == "dev") s.dev = b;
    else if (k == "volume") s.settings.volume = std::max(0.0f, std::min(1.0f, (float)atof(v.c_str())));
    else if (k == "wobble") s.settings.wobble = std::max(0, std::min(2, atoi(v.c_str())));
    else if (k == "dither") s.settings.dither = b;
    else if (k == "affine") s.settings.affine = std::max(0, std::min(2, atoi(v.c_str())));
    else if (k == "fps") s.settings.fps = b;
  }
  return s;
}

void writeSave(const Save& s) {
  std::stringstream o;
  o << "night=" << s.night << "\nbeat5=" << s.beat5 << "\nbeat6=" << s.beat6 << "\nbeatCustom=" << s.beatCustom << "\nbeatMax=" << s.beatMax
    << "\nlore=" << join(s.lore) << "\nmemories=" << join(s.memories) << "\nchallenges=" << join(s.challenges) << "\nheart=" << s.heart
    << "\ntrueEnd=" << s.trueEnd << "\nwalter=" << s.walter << "\ndev=" << s.dev << "\nloreV=" << s.loreV << "\nvolume=" << s.settings.volume
    << "\nwobble=" << s.settings.wobble << "\ndither=" << s.settings.dither << "\naffine=" << s.settings.affine << "\nfps=" << s.settings.fps << "\n";
  std::string str = o.str();
  if (!plat::writeSave(std::vector<uint8_t>(str.begin(), str.end()))) plat::log("could not write the save");
}
