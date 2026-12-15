# Changelog

Each version's section is used as the notes of its GitHub release.

## 1.0.6
- @FORTUNA2170 joins the creators thanked on the start-up screen.
- The office fan stops when the power runs out: no more fan noise or spinning blades in the blackout, and the room's hum goes quiet too.
- NEW GAME asks first when you have nights to lose, so a stray press can't wipe your CONTINUE.
- When two maids come to the same door, the second one waits behind the first instead of walking into the doorway and standing in your office. When the first one leaves, the next steps up to the door.
- The fifth heart's reminder only shows during a night: it no longer stays on the title, in Options or on the game over screen.
- Fixed a stray character in the fifth heart's message.

## 1.0.5
- A controls screen: a PS Vita with a line from each button to what it does. It's one of the start-up screens, and How to Play > CONTROLS shows it any time.
- The game loads behind the start-up screens, with a little clock in the corner until it's done, so the Vita's start-up spinner is gone in a moment. The screens can be skipped once it has loaded.
- Starts faster from the second time on: the compiled shaders are kept in ux0:data/tinheart/cache.
- The papers' pictures and Dean's calls are loaded at start-up, so picking up a paper or a call starting no longer makes the game stutter.
- Fixed: the title music slowly dragged and broke up the longer it played (it also kept using more of the Vita's CPU).
- The FPS counter is off, on or details: only details shows where each frame's time goes.
- The hidden night select is gone: everyone plays the nights in order.

## 1.0.4
- The licences screen names every library the game is built with and links this source code; the licence texts now come with the game (in its `licenses` folder).
- The first version built and released by GitHub.

## 1.0.3
- Faster: the maids are animated on a spare core of the Vita's CPU while the main core draws the frame.
- Maids that are small on screen (far down a hall, on a camera) are drawn from lighter copies of their models.
- The hair and dress physics do less maths per step.

## 1.0.2
- Faster again, aiming for a steady 60 fps: the screen effect is done at half size, the café's fixed parts are drawn in far fewer batches, the maids' skinning does half the maths, and maids on screen move 30 times a second (they're animatronics) while the game runs at 60.
- The FPS counter also shows the longest frame of the last two seconds ("worst").

## 1.0.1
- The maids' models don't explode into long stretched lines any more.
- Faster: the office no longer draws the café behind its walls, and maids nobody can see are animated less often.
- Options > FPS counter also shows where each frame's time goes (game, anim, 3d, post, ui, swap, in ms).

## 1.0
- The whole game on the PS Vita: Nights 1 to 6, the Custom Night with its challenges, the voicemails, the paper trail, the 8-bit memories, the endings, Extras and the secret.
