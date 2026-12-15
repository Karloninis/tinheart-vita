// Sound (audio/audio.ts): every effect in the game is synthesized, like the browser game does with WebAudio, by a
// small node engine in audio.cpp that behaves like the WebAudio nodes the game uses (oscillators, a noise buffer,
// biquad filters, gains with their automation, a wave shaper, an equal-power panner and a compressor on the master).
// The voices (Dean's voicemails, Walter's line) are Vorbis files streamed as they play.
// Every call is queued to the audio thread and runs there against the audio clock.
#pragma once
#include <string>
#include <vector>

struct VoicePlayer {  // a playing voice: how far in, and a way to cut it off
  double startT = 0;
  bool done = false;
  int id = 0;
  float elapsed() const;
  void stop();
};

class Audio {
 public:
  bool init();
  void shutdown();
  bool ready = false;
  void setVolume(float v);
  void update(float dt);  // per frame (the music box's scheduler; the desktop test build also mixes here)
  // ---- office ----
  void click(); void camSwitch(); void tablet(bool up); void dead(); void shutter(int side, bool closed); void blinds(bool closed);
  void breaker(float sec); void fixed(); void faultAlarm(); void bang(int side, bool big); void scratch(float pan); void knock(); void glass();
  void powerDown(); void chime(); void staticBurst(float dur = 2.5f); void paper();
  // ---- the cast ----
  void step(float pan, float near); void skates(float pan, float dur); void rev(float pan); void hum(float pan); void sadTune(float pan);
  void hmph(float pan); void yelp(float pan); void scurry(float pan); void whimper(float pan); void inside(); void scream(); void giggle(float pan);
  // ---- music / PA / phone ----
  void jingle(float pan); void musicBox(float vol = 0.5f); int debugNodes(); void snippet(float pan); void stopMusic(); void ringOnce(); void ring(int n = 2);
  // ---- 8-bit memories ----
  struct Note { int midi; float beats; };
  float chip(const std::vector<Note>& notes, float beat = 0.18f, float vol = 0.1f, int type = 1, float detune = 0);  // returns its length, s
  void stopChips();
  void blip(float pitch = 1); void thunder();
  // ---- loops ----
  void startAmbience(); void stopAmbience(); void setFan(float level); void powerCut(); void setBuzz(int side, bool on); void setCamStatic(bool on); void tick(float dt);
  // ---- voices ----
  void preloadVoice(const std::string& file);  // (1.0.5) read a clip now, so playing it later doesn't wait on the card
  VoicePlayer* playVoice(const std::string& file);  // a voicemail (the answering machine is baked in), or null
  VoicePlayer* playClip(const std::string& file, float vol = 1.3f);  // a clip as it is (Walter's line)
  void pauseAll(bool paused);
  double now() const;
};
extern Audio audio;
