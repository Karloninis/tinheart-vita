// The sound engine (see audio.h) and every sound of audio/audio.ts, rebuilt node for node.
#include "audio.h"
#include "platform.h"
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cmath>
#include <map>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

Audio audio;

namespace {
constexpr int SR = 48000;
constexpr int BLOCK = 64;
constexpr double INF = 1e18;
const float PI = 3.14159265f;
float frandA() { static uint32_t s = 0x9e3779b9u; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s >> 8) * (1.0f / 16777216.0f); }
float midi(float n) { return 440.0f * std::pow(2.0f, (n - 69) / 12.0f); }

// ---------------------------------------------------------------- AudioParam (automation, per sample)
double gNow = 0;  // the audio clock when the queued calls run (a ramp with nothing before it starts here)
struct Node;
struct Param {
  enum Kind { SET, LIN, EXP, TGT };
  struct Ev { Kind k; double t; float v, tc; };
  std::vector<Ev> ev;
  std::vector<Node*> mods;  // audio-rate inputs added to the value
  float v = 0, target = 0;
  double step = 0;
  enum Mode { HOLD, RAMP_LIN, RAMP_EXP, TARGET } mode = HOLD;
  size_t next = 0;
  explicit Param(float x = 0) : v(x) {}
  void add(Kind k, double t, float x, float tc = 0) {
    if (next > 0) { ev.erase(ev.begin(), ev.begin() + next); next = 0; }  // events already applied
    // a ramp with nothing before it starts from the value it has now
    if ((k == LIN || k == EXP) && ev.empty()) ev.push_back({SET, gNow, v, 0});
    size_t i = ev.size();
    while (i > 0 && ev[i - 1].t > t) i--;
    ev.insert(ev.begin() + i, {k, t, x, tc});
  }
  void setValueAtTime(float x, double t) { add(SET, t, x); }
  void linearRampToValueAtTime(float x, double t) { add(LIN, t, x); }
  void exponentialRampToValueAtTime(float x, double t) { add(EXP, t, x); }
  void setTargetAtTime(float x, double t, float tc) { add(TGT, t, x, tc); }
  float tick(double t) {
    while (next < ev.size() && ev[next].t <= t) {
      const Ev e = ev[next];
      if (e.k == TGT) { mode = TARGET; target = e.v; step = std::exp(-1.0 / (std::max(1e-4f, e.tc) * SR)); }
      else { v = e.v; mode = HOLD; }
      next++;
      if (next < ev.size() && (ev[next].k == LIN || ev[next].k == EXP)) {
        double len = std::max(1.0, (ev[next].t - e.t) * SR);
        if (ev[next].k == LIN) { mode = RAMP_LIN; step = (ev[next].v - v) / len; }
        else if (v != 0 && (v > 0) == (ev[next].v > 0)) { mode = RAMP_EXP; step = std::pow((double)ev[next].v / v, 1.0 / len); }
        else mode = HOLD;
      }
    }
    float out = v;
    if (mode == RAMP_LIN) v = (float)(v + step);
    else if (mode == RAMP_EXP) v = (float)(v * step);
    else if (mode == TARGET) v = (float)(target + (v - target) * step);
    return out;
  }
};

// ---------------------------------------------------------------- nodes (pulled once per block)
struct Node {
  std::vector<Node*> in;
  float buf[BLOCK];
  long last = -1;
  virtual ~Node() {}
  const float* pull(long blk, double t0) {
    if (last != blk) { last = blk; process(blk, t0); }
    return buf;
  }
  void sum(long blk, double t0, float* dst) {
    std::memset(dst, 0, sizeof(float) * BLOCK);
    for (Node* n : in) { const float* s = n->pull(blk, t0); for (int i = 0; i < BLOCK; i++) dst[i] += s[i]; }
  }
  void modsInto(Param& p, long blk, double t0, float* dst) {
    std::memset(dst, 0, sizeof(float) * BLOCK);
    for (Node* n : p.mods) { const float* s = n->pull(blk, t0); for (int i = 0; i < BLOCK; i++) dst[i] += s[i]; }
  }
  virtual void process(long blk, double t0) = 0;
  virtual double stopAt() const { return -1; }  // sources: when they stop
};

float sineTab[2049];
struct Osc : Node {  // 0 sine 1 square 2 sawtooth 3 triangle (band-limited edges, like WebAudio's)
  int type = 0;
  Param freq{440};
  float detune = 0;  // cents
  double phase = 0, start = INF, stop = INF;
  static float blep(double t, double dt) {
    if (t < dt) { t /= dt; return (float)(t + t - t * t - 1); }
    if (t > 1 - dt) { t = (t - 1) / dt; return (float)(t * t + t + t + 1); }
    return 0;
  }
  void process(long blk, double t0) override {
    double t1 = t0 + (double)BLOCK / SR;
    if (t1 <= start || t0 >= stop) { std::memset(buf, 0, sizeof buf); return; }
    float mod[BLOCK];
    modsInto(freq, blk, t0, mod);
    float dk = detune != 0 ? std::pow(2.0f, detune / 1200) : 1;
    for (int i = 0; i < BLOCK; i++) {
      double t = t0 + (double)i / SR;
      float f = freq.tick(t);
      if (t < start || t >= stop) { buf[i] = 0; continue; }
      // a frequency can go negative under FM (the bells): the phase then runs backward, as in WebAudio
      double dt = (f + mod[i]) * dk / SR;
      if (dt > 0.49) dt = 0.49;
      if (dt < -0.49) dt = -0.49;
      double adt = std::fabs(dt);
      float s;
      switch (type) {
        case 1: s = (phase < 0.5 ? 1.0f : -1.0f) + blep(phase, adt) - blep(std::fmod(phase + 0.5, 1.0), adt); break;
        case 2: s = (float)(2 * phase - 1) - blep(phase, adt); break;
        case 3: s = (float)(phase < 0.5 ? 4 * phase - 1 : 3 - 4 * phase); break;
        default: { double p = phase * 2048; int k = (int)p; float fr = (float)(p - k); s = sineTab[k] + (sineTab[k + 1] - sineTab[k]) * fr; }
      }
      buf[i] = s;
      phase += dt;
      if (phase >= 1) phase -= 1;
      else if (phase < 0) phase += 1;
    }
  }
  double stopAt() const override { return stop; }
};

std::vector<float> noiseBuf;
struct Noise : Node {
  bool loop = true;
  size_t pos = 0;
  double start = INF, stop = INF;
  size_t loopStart = 0;
  void process(long, double t0) override {
    for (int i = 0; i < BLOCK; i++) {
      double t = t0 + (double)i / SR;
      if (t < start || t >= stop || (!loop && pos >= noiseBuf.size())) { buf[i] = 0; continue; }
      buf[i] = noiseBuf[pos++];
      if (loop && pos >= noiseBuf.size()) pos = loopStart;  // plays from the start, loops back to its loopStart
    }
  }
  double stopAt() const override { return stop; }
};

struct Gain : Node {
  Param gain{1};
  void process(long blk, double t0) override {
    float s[BLOCK], mod[BLOCK];
    sum(blk, t0, s);
    modsInto(gain, blk, t0, mod);
    for (int i = 0; i < BLOCK; i++) buf[i] = s[i] * (gain.tick(t0 + (double)i / SR) + mod[i]);
  }
};

struct Biquad : Node {  // 0 lowpass 1 highpass 2 bandpass (WebAudio's formulas: Q in dB for low/highpass)
  int type = 0;
  Param freq{350};
  float q = 1;
  double x1 = 0, x2 = 0, y1 = 0, y2 = 0, b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
  float lastF = -1;
  void coeffs(float f) {
    f = std::max(1.0f, std::min(f, SR * 0.5f - 1));
    double w = 2 * PI * f / SR, c = std::cos(w), sn = std::sin(w), alpha, a0;
    if (type == 2) {
      alpha = sn / (2 * std::max(0.0001f, q));
      b0 = alpha; b1 = 0; b2 = -alpha;
    } else {
      alpha = sn / (2 * std::pow(10.0, q / 20.0));
      if (type == 0) { b0 = (1 - c) / 2; b1 = 1 - c; b2 = (1 - c) / 2; }
      else { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = (1 + c) / 2; }
    }
    a0 = 1 + alpha;
    b0 /= a0; b1 /= a0; b2 /= a0; a1 = -2 * c / a0; a2 = (1 - alpha) / a0;
    lastF = f;
  }
  void process(long blk, double t0) override {
    float s[BLOCK];
    sum(blk, t0, s);
    float f = freq.tick(t0);
    for (int i = 1; i < BLOCK; i++) freq.tick(t0 + (double)i / SR);
    if (f != lastF) coeffs(f);
    for (int i = 0; i < BLOCK; i++) {
      double y = b0 * s[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
      x2 = x1; x1 = s[i]; y2 = y1; y1 = y;
      buf[i] = (float)y;
    }
  }
};

struct Shaper : Node {
  std::vector<float> curve;
  void process(long blk, double t0) override {
    float s[BLOCK];
    sum(blk, t0, s);
    int n = (int)curve.size();
    for (int i = 0; i < BLOCK; i++) {
      float x = (std::max(-1.0f, std::min(1.0f, s[i])) + 1) * 0.5f * (n - 1);
      int k = std::min(n - 2, (int)x);
      buf[i] = curve[k] + (curve[k + 1] - curve[k]) * (x - k);
    }
  }
};

struct Out;
struct VoiceSrc : Node {  // a Vorbis voice, streamed and resampled to 48 kHz
  Out* owner = nullptr;
  std::vector<uint8_t> data;
  stb_vorbis* vb = nullptr;
  double start = 0, pos = 0, rate = 0.5, stop = INF;
  std::vector<float> pcm;  // decoded, not yet played
  size_t rd = 0;
  bool eof = false;
  ~VoiceSrc() { if (vb) stb_vorbis_close(vb); }
  float sample(size_t i) {
    while (rd + i + 1 >= pcm.size() && !eof) {
      float tmp[1024];
      int n = stb_vorbis_get_samples_float_interleaved(vb, 1, tmp, 1024);
      if (n <= 0) { eof = true; break; }
      if (rd > 4096) { pcm.erase(pcm.begin(), pcm.begin() + rd); rd = 0; }
      pcm.insert(pcm.end(), tmp, tmp + n);
    }
    return rd + i < pcm.size() ? pcm[rd + i] : 0;
  }
  void process(long, double t0) override {
    for (int i = 0; i < BLOCK; i++) {
      double t = t0 + (double)i / SR;
      if (!vb || t < start || t >= stop || (eof && rd + 1 >= pcm.size())) { buf[i] = 0; continue; }
      float fr = (float)pos;
      float a = sample(0), b = sample(1);
      buf[i] = a + (b - a) * fr;
      pos += rate;
      size_t adv = (size_t)pos;
      if (adv > 0) { rd += adv; pos -= adv; }
    }
    if (vb && eof && rd + 1 >= pcm.size() && stop == INF) { stop = t0; ended(t0); }
  }
  void ended(double t0);
  double stopAt() const override { return stop; }
};

// the end of a chain: gain -> equal-power stereo panner -> master. Owns every node of its sound.
struct Out : Node {
  Param gain{1};
  float pan = 0;
  bool direct = false;  // connected straight to the master (mono up-mixed to both sides, no pan law)
  double end = INF;     // when it can go
  bool loop = false;
  int tag = 0;          // 1 = a chiptune bus, 2 = a voice (id in voiceId)
  int voiceId = 0;
  std::vector<std::unique_ptr<Node>> nodes;
  template <class T> T* make() { nodes.emplace_back(new T()); return (T*)nodes.back().get(); }
  void process(long blk, double t0) override { sum(blk, t0, buf); for (int i = 0; i < BLOCK; i++) buf[i] *= gain.tick(t0 + (double)i / SR); }
  void finish() {  // can go once every source has stopped (and the tails have rung out)
    if (loop) return;
    double e = 0;
    for (auto& n : nodes) { double s = n->stopAt(); if (s >= 0) e = std::max(e, s); }
    end = e + 0.4;
  }
};

void VoiceSrc::ended(double t0) { if (owner) owner->end = t0 + 0.1; }

// ---------------------------------------------------------------- the engine
struct Engine {
  std::vector<std::unique_ptr<Out>> voices;
  std::mutex qm;
  std::vector<std::function<void()>> queue;
  std::atomic<long long> samples{0};
  long blk = 0;
  float volume = 0.8f;
  bool paused = false;
  // the master compressor: Chromium's DynamicsCompressor (WebKit's kernel) with the game's settings (threshold
  // -12 dB, knee 6, ratio 10, attack 3 ms, release 250 ms), 6 ms look-ahead and its makeup gain; checked sample for
  // sample against the browser's own render (tools: /tmp/webkit_comp.py)
  struct Comp {
    float linT, slope, K, kneeT, ykneeTdb, kneeTdb, makeup, attackFrames, kA, kB, kC, kD, kE, satReleaseFrames;
    float det = 0, gain = 1, maxAtt = -1;
    static constexpr int PRE = 288;
    float dl[2][512] = {{0}};
    int wr = PRE, rd = 0;
    static float db2lin(float d) { return std::pow(10.0f, d / 20); }
    static float lin2db(float x) { return x > 0 ? 20 * std::log10(x) : -1000; }
    float knee(float x, float k) const { return x < linT ? x : linT + (1 - std::exp(-k * (x - linT))) / k; }
    float sat(float x, float k) const { return x < kneeT ? knee(x, k) : db2lin(ykneeTdb + slope * (lin2db(x) - kneeTdb)); }
    float slopeAt(float x, float k) const {
      if (x < linT) return 1;
      float x2 = x * 1.001f;
      return (lin2db(knee(x2, k)) - lin2db(knee(x, k))) / (lin2db(x2) - lin2db(x));
    }
    Comp() {
      const float dbT = -12, dbK = 6, ratio = 10, attack = 0.003f, release = 0.25f;
      linT = db2lin(dbT); slope = 1 / ratio;
      float x = db2lin(dbT + dbK), lo = 0.1f, hi = 10000, k = 5;
      for (int i = 0; i < 15; i++) { if (slopeAt(x, k) < slope) hi = k; else lo = k; k = std::sqrt(lo * hi); }
      K = k;
      kneeTdb = dbT + dbK; kneeT = db2lin(kneeTdb); ykneeTdb = lin2db(knee(kneeT, K));
      makeup = std::pow(1 / sat(1, K), 0.6f);
      attackFrames = attack * SR;
      float rf = SR * release, y1 = rf * 0.09f, y2 = rf * 0.16f, y3 = rf * 0.42f, y4 = rf * 0.98f;
      kA = 0.9999999999999998f * y1 + 1.8432219684323923e-16f * y2 - 1.9373394351676423e-16f * y3 + 8.824516011816245e-18f * y4;
      kB = -1.5788320352845888f * y1 + 2.3305837032074286f * y2 - 0.9141194204840429f * y3 + 0.1623677525612032f * y4;
      kC = 0.5334142869106424f * y1 - 1.272736789213631f * y2 + 0.9258856042207512f * y3 - 0.18656310191776226f * y4;
      kD = 0.08783463138207234f * y1 - 0.1694162967925622f * y2 + 0.08588057951595272f * y3 - 0.00429891410546283f * y4;
      kE = -0.042416883008123074f * y1 + 0.1115693827987602f * y2 - 0.09764676325265872f * y3 + 0.028494263462021576f * y4;
      satReleaseFrames = 0.0025f * SR;
    }
    // n <= 32 frames (one division)
    void division(float* L, float* R, int n, bool bypass) {
      float scaled = std::asin(std::max(-1.0f, std::min(1.0f, det))) / (0.5f * PI);
      bool releasing = scaled > gain;
      float diff = scaled > 0 ? lin2db(gain / scaled) : 1000;
      float rate;
      if (releasing) {
        maxAtt = -1;
        float x = std::max(-12.0f, std::min(0.0f, diff));
        x = 0.25f * (x + 12);
        float rf = kA + kB * x + kC * x * x + kD * x * x * x + kE * x * x * x * x;
        rate = db2lin(5 / rf);
      } else {
        if (diff != diff || diff > 999) diff = 1;
        if (maxAtt == -1 || maxAtt < diff) maxAtt = diff;
        float eff = std::max(0.5f, maxAtt);
        rate = 1 - std::pow(0.25f / eff, 1 / attackFrames);
      }
      static const float srr2 = 1 - db2lin(-2 / (0.0025f * SR));  // the detector's release below the threshold
      for (int i = 0; i < n; i++) {
        float a = std::max(std::fabs(L[i]), std::fabs(R[i]));
        float att = 1, srr = srr2;
        if (a > linT) {
          att = sat(a, K) / a;
          float attDb = std::max(2.0f, -lin2db(att));
          srr = 1 - db2lin(-attDb / satReleaseFrames);
        }
        det += (att - det) * (att > det ? srr : 1);
        det = std::min(1.0f, det);
        if (rate < 1) gain += (scaled - gain) * rate;
        else gain = std::min(1.0f, gain * rate);
        float g = bypass ? 1 : makeup * std::sin(0.5f * PI * gain);
        dl[0][wr] = L[i]; dl[1][wr] = R[i];
        L[i] = dl[0][rd] * g; R[i] = dl[1][rd] * g;
        wr = (wr + 1) & 511; rd = (rd + 1) & 511;
      }
    }
  } comp;
  double t() const { return (double)samples.load() / SR; }
  void post(std::function<void()> f) { std::lock_guard<std::mutex> l(qm); queue.push_back(std::move(f)); }
  static float curveDb(float x) {
    const float T = -12, W = 6, R = 10;
    if (x < T - W / 2) return x;
    if (x > T + W / 2) return T + (x - T) / R;
    float d = x - T + W / 2;
    return x + (1 / R - 1) * d * d / (2 * W);
  }
  void render(int16_t* out, int frames) {
    std::vector<std::function<void()>> q;
    { std::lock_guard<std::mutex> l(qm); q.swap(queue); }
    gNow = t();
    for (auto& f : q) f();
    for (int done = 0; done < frames; done += BLOCK) {
      double t0 = t();
      gNow = t0;
      float L[BLOCK] = {0}, Rr[BLOCK] = {0};
      if (!paused) {
        for (auto& v : voices) {
          const float* s = v->pull(blk, t0);
          float gl, gr2;
          if (v->direct) gl = gr2 = 1;
          else { float x = (v->pan + 1) * 0.5f; gl = std::cos(x * PI / 2); gr2 = std::sin(x * PI / 2); }
          for (int i = 0; i < BLOCK; i++) { L[i] += s[i] * gl; Rr[i] += s[i] * gr2; }
        }
        voices.erase(std::remove_if(voices.begin(), voices.end(), [&](const std::unique_ptr<Out>& v) { return t0 > v->end; }), voices.end());
        blk++;
        samples += BLOCK;
      }
      int n = std::min(BLOCK, frames - done);
      static const bool bypass = getenv("TINHEART_NOCOMP") != nullptr;
      for (int i = 0; i < BLOCK; i++) { L[i] *= volume; Rr[i] *= volume; }
      comp.division(L, Rr, 32, bypass);
      comp.division(L + 32, Rr + 32, 32, bypass);
      for (int i = 0; i < n; i++) {
        out[(done + i) * 2] = (int16_t)std::max(-32767.0f, std::min(32767.0f, L[i] * 32767));
        out[(done + i) * 2 + 1] = (int16_t)std::max(-32767.0f, std::min(32767.0f, Rr[i] * 32767));
      }
    }
  }
};
Engine E;

// building blocks (audio.ts): run on the audio thread, inside a posted job
Out* out(float pan = 0, float vol = 1) {
  Out* o = new Out();
  o->pan = pan; o->gain.v = vol;
  E.voices.emplace_back(o);
  return o;
}
Noise* noiseSrc(Out* o, bool loop) {
  Noise* n = o->make<Noise>();
  n->loop = loop;
  n->pos = 0;
  n->loopStart = (size_t)(frandA() * SR);  // loopStart = random (0..1 s)
  return n;
}
Biquad* filter(Out* o, int type, float f, float q = 1) { Biquad* b = o->make<Biquad>(); b->type = type; b->freq.v = f; b->q = q; return b; }
Gain* gainNode(Out* o, float v = 1) { Gain* g = o->make<Gain>(); g->gain.v = v; return g; }
void env(Param& g, double t, float a, float peak, float d) {
  g.setValueAtTime(0.0001f, t); g.exponentialRampToValueAtTime(peak, t + a); g.exponentialRampToValueAtTime(0.0001f, t + a + d);
}
enum { LP = 0, HP = 1, BP = 2 };
// short filtered noise hit
void hit(Out* o, Node* dest, double t, float f, float q, float peak, float decay, int type = BP) {
  Noise* s = noiseSrc(o, false);
  Biquad* b = filter(o, type, f, q);
  Gain* g = gainNode(o);
  env(g->gain, t, 0.002f, peak, decay);
  b->in.push_back(s); g->in.push_back(b); dest->in.push_back(g);
  s->start = t; s->stop = t + decay + 0.05;
}
Osc* tone(Out* o, Node* dest, double t, float f, int type, float peak, float decay, float glideTo = 0) {
  Osc* osc = o->make<Osc>();
  Gain* g = gainNode(o);
  osc->type = type; osc->freq.setValueAtTime(f, t);
  if (glideTo > 0) osc->freq.exponentialRampToValueAtTime(glideTo, t + decay);
  env(g->gain, t, 0.004f, peak, decay);
  g->in.push_back(osc); dest->in.push_back(g);
  osc->start = t; osc->stop = t + decay + 0.05;
  return osc;
}
// FM bell (music box, chimes)
void bell(Out* o, Node* dest, double t, float f, float vol, float len = 1.6f) {
  Osc* car = o->make<Osc>();
  Osc* mod = o->make<Osc>();
  Gain* mg = gainNode(o);
  Gain* g = gainNode(o);
  car->freq.v = f; mod->freq.v = f * 3.5f;
  mg->gain.setValueAtTime(f * 2.2f, t); mg->gain.exponentialRampToValueAtTime(f * 0.05f, t + len);
  mg->in.push_back(mod); car->freq.mods.push_back(mg);
  env(g->gain, t, 0.003f, vol, len);
  g->in.push_back(car); dest->in.push_back(g);
  car->start = mod->start = t; car->stop = mod->stop = t + len + 0.1;
}
Out* loopNode(float vol, float pan) {
  Out* o = out(pan, 0);
  o->loop = true;
  o->gain.setTargetAtTime(vol, E.t(), 0.3f);
  return o;
}
bool alive(Out* o) { for (auto& v : E.voices) if (v.get() == o) return true; return false; }
void stopLoop(Out* o) {
  if (!o || !alive(o)) return;
  o->gain.setTargetAtTime(0.0001f, E.t(), 0.15f);
  o->loop = false;
  o->end = E.t() + 0.8;
}

// state the loops and the music box keep (touched only on the audio thread)
Out *fanO = nullptr, *droneO = nullptr, *buzzO[2] = {nullptr, nullptr}, *staticO = nullptr;
// (1.0.5) each note of the music box is its own short sound, tagged MUSIC: they used to pile up inside one
// never-ending sound, so the audio core did a little more work every note until the menu music broke up
constexpr int TAG_MUSIC = 3;
float clankT = 20;
// the music box tune is scheduled from the game thread's update (a setInterval in the browser)
struct Music { bool on = false; float vol = 0.5f; int i = 0; double next = 0; } music;
int voiceIds = 0;
std::vector<std::unique_ptr<VoicePlayer>> players;

void fillCb(int16_t* buf, int frames, void*) { E.render(buf, frames); }
}  // namespace

// ======================================================================== the public calls
float VoicePlayer::elapsed() const { return (float)(E.t() - startT); }
void VoicePlayer::stop() {
  if (done) return;
  done = true;
  int vid = id;
  E.post([vid]() { for (auto& v : E.voices) if (v->tag == 2 && v->voiceId == vid) v->end = E.t(); });
}

bool Audio::init() {
  for (int i = 0; i <= 2048; i++) sineTab[i] = std::sin(i * 2 * PI / 2048);
  noiseBuf.resize(SR * 2);
  for (auto& s : noiseBuf) s = frandA() * 2 - 1;
  ready = true;
  if (!plat::audioStart(fillCb, nullptr)) plat::log("audio: mixed in the main loop (test build)");
  return true;
}
void Audio::shutdown() { plat::audioStop(); }
void Audio::setVolume(float v) { E.post([v]() { E.volume = v; }); }
double Audio::now() const { return E.t(); }
void Audio::pauseAll(bool p) { E.post([p]() { E.paused = p; }); }

void Audio::update(float dt) {
  // the desktop test build has no audio thread: mix as much as the frame lasted
  if (!plat::audioThreaded()) {
    static double owed = 0;
    owed += dt * SR;
    int n = (int)owed / BLOCK * BLOCK;
    if (n > 0) {
      std::vector<int16_t> buf(n * 2);
      E.render(buf.data(), n);
      plat::audioSink(buf.data(), n);
      owed -= n;
    }
  }
  // the music box: an original, slightly broken tune (A minor), looping until stopped
  if (music.on) {
    static const int tune[] = {69, 72, 76, 74, 72, 71, 69, 64, 65, 69, 72, 71, 69, 68, 69, -1, 76, 74, 72, 74, 76, 77, 76, 72, 71, 72, 74, 71, 68, 71, 69, -1};
    const int N = sizeof tune / sizeof tune[0];
    double now = E.t();
    if (music.next < now) music.next = now + 0.1;
    while (music.next < now + 0.3) {
      int n = tune[music.i % N];
      double at = music.next;
      if (n > 0) {
        float f = midi((float)n) * (1 + (frandA() - 0.5f) * 0.006f);
        float vol = music.vol;
        E.post([at, f, vol]() { Out* o = out(-0.55f, vol); o->tag = TAG_MUSIC; bell(o, o, at, f, 0.22f); o->finish(); });
      }
      music.next += 0.44 + frandA() * 0.05 + (music.i % N == N - 1 ? 0.6 : 0);
      music.i++;
    }
  }
}

// ---------------- ambience ----------------
void Audio::startAmbience() {
  E.post([]() {
    stopLoop(fanO); stopLoop(droneO);
    // office fan hum (follows the fan speed) + a low drone
    fanO = loopNode(0.16f, 0);
    Noise* n = noiseSrc(fanO, true);
    Biquad* lp = filter(fanO, LP, 380, 0.7f);
    Biquad* hp = filter(fanO, HP, 50);
    Osc* lfo = fanO->make<Osc>();
    Gain* lg = gainNode(fanO, 0.25f);
    Gain* am = gainNode(fanO, 0.75f);
    lfo->freq.v = 5.6f; lfo->start = E.t();
    lg->in.push_back(lfo); am->gain.mods.push_back(lg);
    lp->in.push_back(n); hp->in.push_back(lp); am->in.push_back(hp); fanO->in.push_back(am);
    Osc* hum = fanO->make<Osc>();
    Gain* hg = gainNode(fanO, 0.05f);
    hum->freq.v = 120; hum->start = E.t();
    hg->in.push_back(hum); fanO->in.push_back(hg);
    n->start = E.t();
    droneO = loopNode(0.05f, 0);
    Osc* a = droneO->make<Osc>();
    Osc* b = droneO->make<Osc>();
    Biquad* lp2 = filter(droneO, LP, 200);
    a->type = 3; b->type = 3; a->freq.v = 55; b->freq.v = 55.6f; a->start = b->start = E.t();
    lp2->in.push_back(a); lp2->in.push_back(b); droneO->in.push_back(lp2);
  });
}
void Audio::stopAmbience() {
  E.post([]() { stopLoop(fanO); stopLoop(droneO); fanO = droneO = nullptr; });
  setBuzz(0, false); setBuzz(1, false); setCamStatic(false);
}
void Audio::setFan(float level) {
  static float last = -1;
  if (std::fabs(level - last) < 0.002f) return;
  last = level;
  // (the whoosh falls off faster than the blades' speed, so a stopping fan goes quiet)
  E.post([level]() { if (fanO && alive(fanO)) fanO->gain.setTargetAtTime(0.16f * level * level, E.t(), 0.15f); });
}
// (1.0.6) the power's out: the room's electric drone dies with it (the fan follows setFan as it stops)
void Audio::powerCut() {
  E.post([]() { if (droneO && alive(droneO)) droneO->gain.setTargetAtTime(0, E.t(), 0.25f); });
}
// occasional distant clanks while the night runs
void Audio::tick(float dt) {
  clankT -= dt;
  if (clankT > 0) return;
  clankT = 14 + frandA() * 26;
  float pan = frandA() * 2 - 1, f = 300 + frandA() * 500, f2 = 160 + frandA() * 80;
  E.post([pan, f, f2]() {
    if (!droneO) return;
    Out* o = out(pan, 0.12f);
    double t = E.t();
    hit(o, o, t, f, 8, 0.9f, 0.5f);
    tone(o, o, t, f2, 0, 0.3f, 0.8f);
    o->finish();
  });
}
void Audio::setBuzz(int side, bool on) {
  static bool state[2] = {false, false};
  if (state[side] == on) return;
  state[side] = on;
  E.post([side, on]() {
    if (on && !buzzO[side]) {
      buzzO[side] = loopNode(0.05f, side == 0 ? -0.8f : 0.8f);
      Osc* o = buzzO[side]->make<Osc>();
      Biquad* bp = filter(buzzO[side], BP, 240, 3);
      o->type = 2; o->freq.v = 120; o->start = E.t();
      bp->in.push_back(o); buzzO[side]->in.push_back(bp);
    } else if (!on && buzzO[side]) { stopLoop(buzzO[side]); buzzO[side] = nullptr; }
  });
}
void Audio::setCamStatic(bool on) {
  static bool state = false;
  if (state == on) return;
  state = on;
  E.post([on]() {
    if (on && !staticO) {
      staticO = loopNode(0.035f, 0);
      Noise* n = noiseSrc(staticO, true);
      Biquad* hp = filter(staticO, HP, 1800);
      n->start = E.t();
      hp->in.push_back(n); staticO->in.push_back(hp);
    } else if (!on && staticO) { stopLoop(staticO); staticO = nullptr; }
  });
}

// ---------------- one-shots ----------------
#define SOUND(...) E.post([=]() { double t = E.t(); (void)t; __VA_ARGS__ });
void Audio::click() { SOUND(Out* o = out(0, 0.6f); tone(o, o, t, 1100, 1, 0.08f, 0.04f); o->finish();) }
void Audio::camSwitch() { SOUND(Out* o = out(0, 0.7f); hit(o, o, t, 3000, 0.5f, 0.35f, 0.22f, HP); o->finish();) }
void Audio::tablet(bool up) {
  SOUND(
    Out* o = out(0, 0.5f);
    Noise* s = noiseSrc(o, false);
    Biquad* bp = filter(o, BP, up ? 400.0f : 1800.0f, 2);
    Gain* g = gainNode(o);
    bp->freq.exponentialRampToValueAtTime(up ? 1800.0f : 400.0f, t + 0.22);
    env(g->gain, t, 0.02f, 0.5f, 0.22f);
    bp->in.push_back(s); g->in.push_back(bp); o->in.push_back(g);
    s->start = t; s->stop = t + 0.3;
    if (up) tone(o, o, t + 0.2, 1500, 1, 0.06f, 0.06f);
    o->finish();)
}
// roll-down shop shutter: rattling slats, then a thud (or a rattle back up)
void Audio::shutter(int side, bool down) {
  std::vector<float> r(12);
  for (auto& x : r) x = frandA();
  SOUND(
    Out* o = out(side == 0 ? -0.75f : 0.75f, 0.9f);
    int n = down ? 9 : 12;
    float span = down ? 0.32f : 0.6f;
    for (int i = 0; i < n; i++) { float k = (float)i / n; hit(o, o, t + (down ? k * k : k) * span, 1400 + r[i] * 900, 6, 0.35f, 0.05f); }
    if (down) { tone(o, o, t + span, 70, 0, 0.9f, 0.35f, 45); hit(o, o, t + span, 400, 1, 0.7f, 0.18f, LP); }
    o->finish();)
}
// something hits the shutter from outside
void Audio::bang(int side, bool heavy) {
  std::vector<float> r(4);
  for (auto& x : r) x = frandA();
  SOUND(
    Out* o = out(side == 0 ? -0.8f : 0.8f, heavy ? 1.2f : 0.85f);
    const float fs[4] = {182, 431, 797, 1310};
    for (int i = 0; i < 4; i++) tone(o, o, t, fs[i] * (0.97f + r[i] * 0.06f), 0, 0.35f, heavy ? 0.9f : 0.6f);
    hit(o, o, t, 900, 0.8f, 0.9f, 0.25f); tone(o, o, t, 60, 0, 1, 0.4f, 35);
    if (heavy) for (int i = 1; i < 4; i++) hit(o, o, t + i * 0.06, 1500, 5, 0.25f, 0.05f);
    o->finish();)
}
// animatronic footstep with a servo whine; near 0..1
void Audio::step(float pan, float near) {
  if (near <= 0) return;
  SOUND(
    Out* o = out(pan, 0.25f + 0.75f * near);
    for (double d : {0.0, 0.42}) { tone(o, o, t + d, 95, 0, 0.7f, 0.18f, 55); hit(o, o, t + d, 600, 1, 0.3f, 0.08f, LP); }
    tone(o, o, t + 0.08, 700, 2, 0.025f, 0.25f, 1150);
    o->finish();)
}
// a quick scurry away (Goma fleeing the light)
void Audio::scurry(float pan) { SOUND(Out* o = out(pan, 0.6f); for (int i = 0; i < 7; i++) hit(o, o, t + i * 0.09, 500, 1, 0.4f * (1 - i / 8.0f), 0.06f, LP); o->finish();) }
// Yuzu's sprint: a hard kick-off scrape you can't miss, then the wheels roaring louder the closer she gets
void Audio::skates(float pan, float dur) {
  SOUND(
    Out* o = out(pan, 1);
    Noise* n = noiseSrc(o, false);
    Biquad* lp = filter(o, LP, 320, 1.5f);
    Gain* am = gainNode(o, 0.5f);
    Gain* g = gainNode(o);
    Osc* lfo = o->make<Osc>();
    Gain* lg = gainNode(o, 0.5f);
    lfo->freq.v = 17; lfo->freq.linearRampToValueAtTime(30, t + dur);
    lg->in.push_back(lfo); am->gain.mods.push_back(lg);
    g->gain.setValueAtTime(0.0001f, t); g->gain.exponentialRampToValueAtTime(0.35f, t + 0.08); g->gain.linearRampToValueAtTime(1.0f, t + dur);
    g->gain.exponentialRampToValueAtTime(0.0001f, t + dur + 0.15);
    lp->freq.setValueAtTime(320, t); lp->freq.exponentialRampToValueAtTime(1100, t + dur);
    lp->in.push_back(n); am->in.push_back(lp); g->in.push_back(am); o->in.push_back(g);
    n->start = lfo->start = t; n->stop = lfo->stop = t + dur + 0.2;
    // the kick-off: wheels biting the floor
    hit(o, o, t, 2200, 1.5f, 0.7f, 0.25f, BP);
    tone(o, o, t, 300, 2, 0.25f, 0.35f, 900);
    o->finish();)
}
// Yuzu crouched and ready: she spins her wheels (a warning: she's about to go)
void Audio::rev(float pan) {
  SOUND(
    Out* o = out(pan, 0.55f);
    for (int i = 0; i < 2; i++) {
      Noise* s = noiseSrc(o, false);
      Biquad* b = filter(o, BP, 900, 2);
      Gain* g = gainNode(o);
      double st = t + i * 0.32;
      b->freq.setValueAtTime(500, st); b->freq.exponentialRampToValueAtTime(1800, st + 0.25);
      env(g->gain, st, 0.02f, 0.6f, 0.26f);
      b->in.push_back(s); g->in.push_back(b); o->in.push_back(g);
      s->start = st; s->stop = st + 0.32;
    }
    o->finish();)
}
void Audio::powerDown() {
  SOUND(
    Out* o = out(0, 0.6f);
    Osc* osc = o->make<Osc>();
    Biquad* lp = filter(o, LP, 1500);
    Gain* g = gainNode(o);
    osc->type = 2; osc->freq.setValueAtTime(220, t); osc->freq.exponentialRampToValueAtTime(28, t + 2.2);
    lp->freq.exponentialRampToValueAtTime(80, t + 2.2);
    g->gain.setValueAtTime(0.5f, t); g->gain.exponentialRampToValueAtTime(0.0001f, t + 2.4);
    lp->in.push_back(osc); g->in.push_back(lp); o->in.push_back(g);
    osc->start = t; osc->stop = t + 2.5;
    hit(o, o, t, 2000, 1, 0.5f, 0.3f, HP);
    o->finish();)
}
void Audio::musicBox(float vol) {
  stopMusic();
  music.on = true; music.vol = vol; music.i = 0; music.next = 0;
}
void Audio::stopMusic() {
  music.on = false;
  E.post([]() {  // the notes still ringing fade out
    for (auto& v : E.voices)
      if (v->tag == TAG_MUSIC) { v->gain.setTargetAtTime(0.0001f, E.t(), 0.2f); v->end = std::min(v->end, E.t() + 1.6); }
  });
}
int Audio::debugNodes() {  // the test build: how much the mixer is carrying (sounds, nodes)
  size_t n = 0;
  for (auto& v : E.voices) n += v->nodes.size();
  return (int)(E.voices.size() * 100000 + n);
}
// the jumpscare scream: detuned saws with jittering pitch through distortion, noise, a low growl
void Audio::scream() {
  std::vector<float> r(4 * 60);
  for (auto& x : r) x = frandA();
  SOUND(
    const float dur = 1.35f;
    Out* o = out(0, 1.0f);
    Shaper* sh = o->make<Shaper>();
    sh->curve.resize(1024);
    for (int i = 0; i < 1024; i++) { float x = (i / 1023.0f) * 2 - 1; sh->curve[i] = std::tanh(x * 6); }
    Gain* g = gainNode(o);
    g->gain.setValueAtTime(0.0001f, t); g->gain.exponentialRampToValueAtTime(0.9f, t + 0.015); g->gain.setValueAtTime(0.9f, t + dur - 0.3);
    g->gain.exponentialRampToValueAtTime(0.0001f, t + dur);
    g->in.push_back(sh); o->in.push_back(g);
    const float bases[4] = {370, 520, 690, 140};
    for (int b = 0; b < 4; b++) {
      Osc* osc = o->make<Osc>();
      osc->type = bases[b] < 200 ? 1 : 2;
      int steps = (int)(dur / 0.025f);
      for (int k = 0; k < steps; k++) osc->freq.setValueAtTime(bases[b] * (0.85f + r[(b * 60 + k) % r.size()] * 0.3f) * (1 + k * 0.004f), t + k * 0.025);
      Gain* og = gainNode(o, bases[b] < 200 ? 0.5f : 0.28f);
      og->in.push_back(osc); sh->in.push_back(og);
      osc->start = t; osc->stop = t + dur;
    }
    Noise* n = noiseSrc(o, false);
    Biquad* bp = filter(o, BP, 1800, 0.7f);
    Gain* ng = gainNode(o, 0.8f);
    bp->freq.exponentialRampToValueAtTime(3500, t + dur);
    bp->in.push_back(n); ng->in.push_back(bp); sh->in.push_back(ng);
    n->start = t; n->stop = t + dur;
    o->finish();)
}
// loud static (game over)
void Audio::staticBurst(float dur) {
  SOUND(
    Out* o = out(0, 0.35f);
    Noise* n = noiseSrc(o, false);
    Biquad* hp = filter(o, HP, 800);
    Gain* g = gainNode(o);
    g->gain.setValueAtTime(0.8f, t); g->gain.exponentialRampToValueAtTime(0.0001f, t + dur);
    hp->in.push_back(n); g->in.push_back(hp); o->in.push_back(g);
    n->start = t; n->stop = t + dur;
    o->finish();)
}
// 6 AM: an original rising chime
void Audio::chime() {
  SOUND(Out* o = out(0, 0.8f); const int ns[7] = {72, 76, 79, 84, 88, 84, 91}; for (int i = 0; i < 7; i++) bell(o, o, t + i * 0.32, midi((float)ns[i]), 0.35f, 2.2f); o->finish();)
}
// old phone ringing n times
void Audio::ring(int times) {
  SOUND(
    Out* o = out(0.35f, 0.35f);
    for (int r = 0; r < times; r++) {
      double tt = t + r * 2.2;
      for (float f : {440.0f, 480.0f}) {
        Osc* osc = o->make<Osc>();
        Osc* am = o->make<Osc>();
        Gain* ag = gainNode(o, 0.5f);
        Gain* g = gainNode(o, 0);
        osc->freq.v = f; am->freq.v = 20;
        ag->in.push_back(am); g->gain.mods.push_back(ag);
        g->gain.setValueAtTime(0.5f, tt); g->gain.setValueAtTime(0, tt + 1.2);
        g->in.push_back(osc); o->in.push_back(g);
        osc->start = am->start = tt; osc->stop = am->stop = tt + 1.3;
      }
    }
    tone(o, o, t + times * 2.2, 1000, 0, 0.4f, 0.35f);  // the machine picks up
    o->finish();)
}
// the café jingle through an old PA speaker in some room (an original tune)
void Audio::jingle(float pan) {
  std::vector<float> r(10);
  for (auto& x : r) x = frandA();
  SOUND(
    Out* o = out(pan, 0.5f);
    Biquad* bp = filter(o, BP, 1400, 0.9f);
    Shaper* sh = o->make<Shaper>();
    sh->curve.resize(256);
    for (int i = 0; i < 256; i++) { float x = (i / 255.0f) * 2 - 1; sh->curve[i] = std::tanh(x * 3); }
    sh->in.push_back(bp); o->in.push_back(sh);
    const int ns[10] = {72, 76, 79, 84, 81, 79, 76, 77, 74, 72};
    const float ds[10] = {0.2f, 0.2f, 0.2f, 0.4f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.6f};
    double tt = t;
    for (int i = 0; i < 10; i++) { bell(o, bp, tt, midi((float)ns[i]) * (1 + (r[i] - 0.5f) * 0.01f), 0.3f, 0.6f); tt += ds[i]; }
    o->finish();)
}
// the window blinds rattling down (fast) or up (slower)
void Audio::blinds(bool down) {
  std::vector<float> r(16);
  for (auto& x : r) x = frandA();
  SOUND(
    Out* o = out(-0.35f, 0.5f);
    int n = down ? 12 : 16;
    float len = down ? 0.33f : 0.55f;
    for (int i = 0; i < n; i++) hit(o, o, t + ((float)i / n) * len, 2600 + r[i] * 1800, 5, 0.3f, 0.03f);
    tone(o, o, t + len, 130, 0, 0.35f, 0.12f);
    o->finish();)
}
// picking up a piece of paper: a rustle and a soft two-note chime
void Audio::paper() {
  std::vector<float> r(10);
  for (auto& x : r) x = frandA();
  SOUND(
    Out* o = out(0, 0.5f);
    for (int i = 0; i < 5; i++) hit(o, o, t + i * 0.05 + r[i] * 0.03, 3500 + r[i + 5] * 2500, 1.2f, 0.35f, 0.06f, HP);
    bell(o, o, t + 0.12, 988, 0.22f, 0.9f); bell(o, o, t + 0.3, 1319, 0.22f, 1.2f);
    o->finish();)
}
// Parfait humming her song right outside a door
void Audio::hum(float pan) {
  SOUND(
    Out* o = out(pan, 0.16f);
    Biquad* lp = filter(o, LP, 1400, 0.7f);
    o->in.push_back(lp);
    const int ns[4] = {76, 79, 81, 79};
    for (int i = 0; i < 4; i++) {
      Osc* osc = o->make<Osc>();
      Gain* g = gainNode(o);
      double st = t + i * 0.32;
      float f = midi((float)ns[i]);
      osc->type = 3; osc->freq.setValueAtTime(f, st); osc->freq.linearRampToValueAtTime(f * 1.01f, st + 0.3);
      env(g->gain, st, 0.04f, 0.7f, 0.3f);
      g->in.push_back(osc); lp->in.push_back(g);
      osc->start = st; osc->stop = st + 0.4;
    }
    o->finish();)
}
// someone just got into the office (Parfait, while you were on the tablet): a giggle right behind you
void Audio::inside() {
  giggle(0);
  SOUND(Out* o = out(0, 0.5f); bell(o, o, t + 0.15, 1046, 0.18f, 1.4f); bell(o, o, t + 0.15, 1244, 0.12f, 1.4f); o->finish();)
}
// Goma, shy, reaching the east door
void Audio::whimper(float pan) {
  SOUND(
    Out* o = out(pan, 0.22f);
    Biquad* bp = filter(o, BP, 900, 3);
    o->in.push_back(bp);
    Osc* osc = o->make<Osc>();
    Gain* g = gainNode(o);
    osc->type = 2; osc->freq.setValueAtTime(620, t); osc->freq.exponentialRampToValueAtTime(380, t + 0.5);
    env(g->gain, t, 0.05f, 0.6f, 0.5f);
    g->in.push_back(osc); bp->in.push_back(g);
    osc->start = t; osc->stop = t + 0.6;
    o->finish();)
}
// Goma scared off by the light: a squeak
void Audio::yelp(float pan) { SOUND(Out* o = out(pan, 0.35f); tone(o, o, t, 1500, 1, 0.25f, 0.12f, 2600); o->finish();) }
// Parfait giving up at a shut door: her song winding down
void Audio::sadTune(float pan) {
  SOUND(Out* o = out(pan, 0.2f); const int ns[4] = {79, 77, 74, 71}; for (int i = 0; i < 4; i++) bell(o, o, t + i * 0.28, midi((float)ns[i]) * (1 - i * 0.004f), 0.22f, 1.0f); o->finish();)
}
// Mint giving up: an annoyed huff
void Audio::hmph(float pan) { SOUND(Out* o = out(pan, 0.4f); hit(o, o, t, 700, 1.2f, 0.5f, 0.18f, LP); tone(o, o, t + 0.05, 260, 2, 0.18f, 0.22f, 160); o->finish();) }
// fingernails dragged down the shut shutter
void Audio::scratch(float pan) {
  std::vector<float> r(3);
  for (auto& x : r) x = frandA();
  SOUND(
    Out* o = out(pan, 0.7f);
    for (int i = 0; i < 3; i++) {
      Noise* s = noiseSrc(o, false);
      Biquad* b = filter(o, BP, 2400, 6);
      Gain* g = gainNode(o);
      double st = t + i * 0.24 + r[i] * 0.05;
      b->freq.setValueAtTime(3200, st); b->freq.exponentialRampToValueAtTime(1300, st + 0.2);
      env(g->gain, st, 0.01f, 0.5f, 0.2f);
      b->in.push_back(s); g->in.push_back(b); o->in.push_back(g);
      s->start = st; s->stop = st + 0.26;
    }
    o->finish();)
}
// knuckles on the office window
void Audio::knock() {
  SOUND(Out* o = out(-0.2f, 0.8f); for (int i = 0; i < 3; i++) { hit(o, o, t + i * 0.16, 2400, 4, 0.6f, 0.05f); tone(o, o, t + i * 0.16, 180, 0, 0.4f, 0.08f); } o->finish();)
}
void Audio::glass() {
  std::vector<float> r(42);
  for (auto& x : r) x = frandA();
  SOUND(
    Out* o = out(-0.2f, 1);
    hit(o, o, t, 3500, 0.6f, 1, 0.5f, HP);
    for (int i = 0; i < 14; i++) tone(o, o, t + r[i] * 0.6, 2500 + r[i + 14] * 4000, 0, 0.15f, 0.15f + r[i + 28] * 0.3f);
    o->finish();)
}
// a system tripped
void Audio::faultAlarm() {
  SOUND(
    Out* o = out(0.5f, 0.45f);
    for (int i = 0; i < 3; i++) { tone(o, o, t + i * 0.5, 880, 1, 0.25f, 0.2f); tone(o, o, t + i * 0.5 + 0.22, 660, 1, 0.25f, 0.2f); }
    tone(o, o, t, 55, 2, 0.3f, 1.2f, 40);
    o->finish();)
}
// RESET on the breaker box: a clunk, then a hum rising while it reboots
void Audio::breaker(float sec) {
  SOUND(
    Out* o = out(0.5f, 0.7f);
    tone(o, o, t, 70, 0, 0.9f, 0.25f, 40); hit(o, o, t, 1200, 2, 0.6f, 0.06f);
    Osc* osc = o->make<Osc>();
    Biquad* lp = filter(o, LP, 600);
    Gain* g = gainNode(o);
    osc->type = 2; osc->freq.setValueAtTime(60, t); osc->freq.exponentialRampToValueAtTime(240, t + sec);
    g->gain.setValueAtTime(0.0001f, t); g->gain.exponentialRampToValueAtTime(0.12f, t + 0.3); g->gain.setValueAtTime(0.12f, t + sec - 0.1);
    g->gain.exponentialRampToValueAtTime(0.0001f, t + sec);
    lp->in.push_back(osc); g->in.push_back(lp); o->in.push_back(g);
    osc->start = t; osc->stop = t + sec + 0.1;
    o->finish();)
}
void Audio::fixed() { SOUND(Out* o = out(0.5f, 0.6f); bell(o, o, t, 1318, 0.3f, 0.8f); bell(o, o, t + 0.12, 1760, 0.3f, 1); o->finish();) }
// pressing a button whose system is dead
void Audio::dead() { SOUND(Out* o = out(0, 0.6f); tone(o, o, t, 110, 1, 0.15f, 0.25f); o->finish();) }
// scares: a far-off giggle, one ring of the phone, a few notes of the music box
void Audio::giggle(float pan) {
  SOUND(
    Out* o = out(pan, 0.22f);
    Biquad* bp = filter(o, BP, 1100, 2);
    o->in.push_back(bp);
    for (int i = 0; i < 6; i++) {
      Osc* osc = o->make<Osc>();
      Gain* g = gainNode(o);
      double st = t + i * 0.13;
      osc->type = 2; osc->freq.setValueAtTime(820.0f - i * 45, st); osc->freq.exponentialRampToValueAtTime(600.0f - i * 40, st + 0.1);
      env(g->gain, st, 0.01f, 0.5f, 0.1f);
      g->in.push_back(osc); bp->in.push_back(g);
      osc->start = st; osc->stop = st + 0.14;
    }
    o->finish();)
}
void Audio::ringOnce() {
  SOUND(
    Out* o = out(0.35f, 0.3f);
    for (float f : {440.0f, 480.0f}) {
      Osc* osc = o->make<Osc>();
      Gain* g = gainNode(o);
      osc->freq.v = f;
      g->gain.setValueAtTime(0.4f, t); g->gain.setValueAtTime(0, t + 0.9);
      g->in.push_back(osc); o->in.push_back(g);
      osc->start = t; osc->stop = t + 1;
    }
    o->finish();)
}
void Audio::snippet(float pan) {
  SOUND(Out* o = out(pan, 0.18f); const int ns[4] = {69, 72, 76, 74}; for (int i = 0; i < 4; i++) bell(o, o, t + i * 0.5, midi((float)ns[i]), 0.25f); o->finish();)
}

// ---------------- 8-bit memories ----------------
float Audio::chip(const std::vector<Note>& notes, float beat, float vol, int type, float detune) {
  float total = 0;
  for (auto& n : notes) total += n.beats * beat;
  std::vector<float> r(notes.size());
  for (auto& x : r) x = frandA();
  E.post([=]() {
    Out* o = out(0, vol);
    o->direct = true; o->tag = 1;
    double tt = E.t() + 0.02;
    for (size_t k = 0; k < notes.size(); k++) {
      float d = notes[k].beats * beat;
      if (notes[k].midi > 0) {
        Osc* osc = o->make<Osc>();
        Gain* g = gainNode(o);
        osc->type = type; osc->freq.v = midi((float)notes[k].midi); osc->detune = detune * (r[k] - 0.5f);
        g->gain.setValueAtTime(0.0001f, tt); g->gain.linearRampToValueAtTime(1, tt + 0.005); g->gain.setValueAtTime(1, tt + d * 0.7);
        g->gain.linearRampToValueAtTime(0.0001f, tt + d * 0.95);
        g->in.push_back(osc); o->in.push_back(g);
        osc->start = tt; osc->stop = tt + d;
      }
      tt += d;
    }
    o->finish();
  });
  return total;
}
void Audio::stopChips() { E.post([]() { for (auto& v : E.voices) if (v->tag == 1) { v->gain.setTargetAtTime(0, E.t(), 0.03f); v->end = E.t() + 0.4; } }); }
void Audio::blip(float pitch) { SOUND(Out* o = out(0, 0.5f); tone(o, o, t, 880 * pitch, 1, 0.05f, 0.03f); o->finish();) }
void Audio::thunder() { SOUND(Out* o = out(0, 0.9f); hit(o, o, t, 300, 0.5f, 1, 1.4f, LP); hit(o, o, t + 0.15, 120, 0.7f, 0.8f, 2.2f, LP); o->finish();) }

// ---------------- voices ----------------
// (1.0.5) the clips read at start-up (Audio::preloadVoice), so starting one doesn't wait on the memory card
static std::map<std::string, std::vector<uint8_t>> voiceFiles;
void Audio::preloadVoice(const std::string& file) {
  if (voiceFiles.count(file)) return;
  std::vector<uint8_t> d = plat::readFile("assets/" + file);
  if (d.empty()) plat::log("audio: no %s", file.c_str());
  else voiceFiles[file] = std::move(d);
}
static VoicePlayer* startVoice(const std::string& file, float pan, float vol) {
  auto pre = voiceFiles.find(file);
  std::vector<uint8_t> d = pre != voiceFiles.end() ? pre->second : plat::readFile("assets/" + file);
  if (d.empty()) { plat::log("audio: no %s", file.c_str()); return nullptr; }
  players.emplace_back(new VoicePlayer());
  VoicePlayer* p = players.back().get();
  p->id = ++voiceIds;
  p->startT = E.t() + 0.03;
  int id = p->id;
  double at = p->startT;
  auto data = std::make_shared<std::vector<uint8_t>>(std::move(d));
  E.post([=]() {
    Out* o = out(pan, vol);
    o->tag = 2; o->voiceId = id;
    VoiceSrc* v = o->make<VoiceSrc>();
    v->owner = o;
    v->data = *data;
    int err = 0;
    v->vb = stb_vorbis_open_memory(v->data.data(), (int)v->data.size(), &err, nullptr);
    if (v->vb) { stb_vorbis_info inf = stb_vorbis_get_info(v->vb); v->rate = inf.sample_rate / (double)SR; }
    else { v->stop = at; o->end = at; }
    v->start = at;
    o->in.push_back(v);
  });
  while (players.size() > 16) players.erase(players.begin());  // old handles (the game drops them long before)
  return p;
}
VoicePlayer* Audio::playVoice(const std::string& file) { return startVoice(file, 0.3f, 1.15f); }
VoicePlayer* Audio::playClip(const std::string& file, float vol) { return startVoice(file, 0, vol); }

// the voice decoder (stb_vorbis, public domain / MIT)
#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
