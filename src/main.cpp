// Café Tin Heart: Closing Time — PS Vita port. The loop: poll the pad, run a frame of the game, show it.
// The desktop test build also runs scripted steps (see platform.h Script) and saves screenshots.
#include "game.h"
#include "platform.h"

int main(int argc, char** argv) {
  if (!plat::init(argc, argv)) return 1;
  static Game game;
  game.init();
  plat::Script step;
  bool scripted = plat::nextScriptStep(step);
  int stepFrame = 0;
  double last = plat::now(), logT = 0;
  while (plat::running() || scripted) {
    Input in;
    plat::poll(in);
    double now = plat::now();
    float dt = (float)(now - last);
    if (dt > 0.1f) dt = 0.1f;
    if (dt <= 0) dt = 1.0f / 30;
    last = now;
    // (1.0.5) a scripted step waits until the game has loaded, unless it's marked early=1 (to look at the loading)
    bool stepNow = scripted && (game.loaded || step.early);
    if (stepNow) {
      if (stepFrame == 0) {
        if (step.hasYaw) game.view.look(step.yaw);
        if (step.cam == -1) { game.cams.up = false; game.cams.anim = 0; }
        if (step.cam >= 0) { game.cams.up = true; game.cams.anim = 1; game.cams.current = step.cam; game.cams.burst = 0; }
        if (step.press) in.pressed |= step.press;
        if (step.tapX >= 0) { in.touches = 0; }
        for (auto& c : step.cmds) game.command(c.first, c.second);
        if (!step.ch.empty()) {
          game.refChar = step.ch;
          for (auto& c : game.cast.chars) c.visible = false;
          if (Character* c = game.cast.get(step.ch)) {
            c->visible = true; c->twitchOn = false; c->motion = M_STILL; c->hasLook = false; c->scream_ = 0; c->glow = 1;
            c->setVariant(""); c->place(0, -1.9f, 0);
          }
        }
      }
      in.held |= step.hold;
      // a scripted tap: touch down on the first frame, let go on the second
      if (step.tapX >= 0 && stepFrame <= 1) {
        if (stepFrame == 0) { in.touches = 1; in.tx[0] = step.tapX; in.ty[0] = step.tapY; }
      }
    }
    game.frame(dt, in);
    double ps0 = plat::now();
    plat::present();
    game.perfSwap = (plat::now() - ps0) * 1000;  // waiting on the GPU / the display (the FPS counter's "swap")
    logT += dt;
#ifndef __vita__
    if (logT >= 5) { logT = 0; plat::log("%d draws", game.gfx.drawsLastFrame); }  // (not on the Vita: each log line opens the file)
#endif
    if (stepNow && ++stepFrame >= step.frames) {
      plat::screenshot(step.shot);
      plat::log("shot %s (%d draws, %d of them the cast)", step.shot.c_str(), game.gfx.drawsLastFrame, game.gfx.castR.drawsLastFrame);
      scripted = plat::nextScriptStep(step);
      stepFrame = 0;
    }
  }
  plat::shutdown();
  return 0;
}
