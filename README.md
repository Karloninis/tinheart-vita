# Café Tin Heart: Closing Time (PS Vita)

An original night-guard survival horror game by Karlo, with PS1-style graphics, running natively on hacked PS Vitas.

![The office](docs/screenshots/1-office.png)

You're the night guard of Café Tin Heart, a closed-down robot-maid café. From midnight to 6 AM, four animatronic maids
move through the building. Watch them on eight cameras, use the doors, hall lights and window blinds to keep them out,
and don't run out of power. Six nights, a Custom Night with challenges, voicemails, a paper trail, 8-bit memories,
several endings, Extras and a secret.

| | |
|---|---|
| ![A camera feed](docs/screenshots/2-camera.png) | ![A jumpscare](docs/screenshots/3-jumpscare.png) |
| ![The title screen](docs/screenshots/4-title.png) | ![An 8-bit memory](docs/screenshots/5-memory.png) |

## Install

You need a hacked Vita ([vita.hacks.guide](https://vita.hacks.guide)) with `libshacccg.suprx` (run ShaRKBR33D once).
Download `TinHeart.vpk` from the [latest release](../../releases/latest) and install it with VitaShell.
The full steps and the controls are in [How-to-install.txt](How-to-install.txt).

## Building

- VitaSDK, 2026.08 series ([vdpm](https://github.com/vitasdk/vdpm)), with
  `vdpm install vitaGL vitaShaRK libmathneon SceShaccCgExt taihen`.
- `cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake && cmake --build build`
  gives `build/TinHeart.vpk`.
- A desktop test build (Linux, Mesa GLES2, scripted input, screenshots): `cmake -S . -B build-desk && cmake --build build-desk`.
  [PLAN.md](PLAN.md) has the notes: its test scripts, and what vitaGL's shader translator accepts.
- `tools/` holds the scripts that exported the art from the PC/browser version of the game (they need its source).

## Releases and VitaDB

Every push builds the VPK: the Actions tab, then the run, then Artifacts.

To publish a version, raise [version.txt](version.txt), add its section to [CHANGELOG.md](CHANGELOG.md) and push to
`main`. The [workflow](.github/workflows/build.yml) then makes the GitHub release `vX.Y.Z` with the VPK and, once the
repository has VitaDB's secret as the Actions secret `VITADB_SECRET`, tells [VitaDB](https://www.rinnegatamante.eu/vitadb/)
about it. "Run workflow" on the Actions tab tells VitaDB about the current version again.

## Credits

Created by Karlo. The PS Vita port was made with help from Claude (Anthropic's AI), as I'm new to Vita development.
The character voices are AI text-to-speech. The PS Vita on the controls screen is
["PlayStation Vita illustration"](https://commons.wikimedia.org/wiki/File:PlayStation_Vita_illustration.svg) by Tokyoship
(Wikimedia Commons, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)), with its logos taken off.
The libraries, fonts, base models and voices are credited in [assets/licenses.txt](assets/licenses.txt).
Licence: [LICENSE.md](LICENSE.md).
