# Linda3 Again Recompiled

A static recompilation of **Linda3 Again** (PlayStation, SCPS-10039) with the English fan translation v0.95.9, for Linux and Windows. The game's own code is translated to C and compiled for your PC, from your own disc image.

![The overworld in the rain](docs/images/overworld.jpg)

**No game code or data is in this repository**, and none will be in any release. You need your own copy of the game.

## The exact version needed

**Linda3 Again for the PlayStation, Japan, SCPS-10039, with the English fan translation v0.95.9 already applied.** It has to be exactly this. The untranslated Japanese disc, another version of the translation, and the PC Engine and Saturn games will not work.

| | |
|---|---|
| Format | `.bin` + `.cue`, one track, 2352 bytes a sector (not `.iso` or `.chd`) |
| Size of the `.bin` | 733,026,672 bytes |
| CRC-32 | `6a972dbb` |
| MD5 | `10b44bffbbbc19fc43936389c65a5d40` |
| SHA-1 | `31a56875d449c0ed89cf0d766d7777a5b95b7219` |

`python3 tools/linda3disc.py check YOUR.cue` tells you whether yours is the right one.

**There is no release yet**: the launcher and the packages are still to be made. See [Status](#status).

## Screenshots

| | |
|---|---|
| ![OzSAT](docs/images/ozsat.jpg) | ![The forest from above](docs/images/overworld-forest.jpg) |
| ![Snow](docs/images/snow.jpg) | ![A hospital ward](docs/images/hospital.jpg) |
| ![At home](docs/images/home.jpg) | ![A movie](docs/images/movie.jpg) |
| ![A battle against a Madam Rose](docs/images/battle.jpg) | ![The doctor has advice](docs/images/dialogue.jpg) |

### Stretch to 16:9

The game is made for 4:3 and stays that way unless you turn this on. It widens the finished picture, movies too.

![The overworld, stretched to 16:9](docs/images/stretch-overworld.jpg)

![The graveyard, stretched to 16:9](docs/images/stretch-graveyard.jpg)

![OzSAT, stretched to 16:9](docs/images/stretch-ozsat.jpg)

### PC options

Escape, F1 or both stick buttons (L3 + R3) open them at any time.

![Display options](docs/images/options-display.jpg)

| | |
|---|---|
| ![Keyboard options](docs/images/options-keyboard.jpg) | ![Controller options](docs/images/options-controller.jpg) |
| ![Saves: quick saves and memory cards](docs/images/options-saves.jpg) | ![The stretch option turned on](docs/images/options-stretch.jpg) |

## Status

- [x] The disc is checked and the game's code is translated to C and compiled
- [x] Logos, movies, main menu, memory card, scenario choice and the first scene run, in English
- [x] The options menu in the game: display (4K, window size, full screen, VSync), sound, keyboard, controller, quick saves, memory cards
- [x] "Stretch to 16:9", off by default
- [x] A tool that visits the game's areas and movies and takes pictures of them, to find drawing faults
- [ ] Longer play: more battles, saving and loading in the game, the other scenarios
- [ ] The launcher: where the disc image is and where to build
- [ ] Packages for Linux and Windows, RecompLauncher (`recomplauncher.json` is a draft)

## Building from source

For developers; players will not need any of this. Linux, with a C and C++ compiler, CMake, Ninja, Python 3 and SDL3.

1. Get [PSXRecomp](https://github.com/RetroPortingToolKit/psxrecomp) at `a6a2d6d3e8d397a3851fc019690ca9a6e6158b92`, with its submodules, as `psxrecomp/` in this folder, and run `git apply ../patches/psxrecomp-sprite-offset-wrap.patch` in it.
2. `python3 tools/linda3disc.py extract YOUR.cue disc`, and put a `disc/linda3.cue` that names your `.bin` beside the files.
3. Build PSXRecomp's `recompiler/`, then translate the game: `psxrecomp-game --config game.toml`, and the translation's own code: `python3 psxrecomp/tools/aot_overlay_pipeline.py static --profile aot/overlays.json --game-toml game.toml --disc disc/linda3.cue --recompiler PATH/TO/psxrecomp-game --work-dir WORK --out-dir generated --cps`
4. `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build --target psx-runtime`

`python3 -m unittest discover -s tests` tests the disc tool. `tools/play.py`, `tools/menu_keys.py` and `tools/tour.py` run the built game and take pictures. [Design](docs/DESIGN.md) and [game internals](docs/GAME-INTERNALS.md) have the details.

## Licence

This project's own code is under the [GNU GPL v3](LICENSE). Not covered by it:

- **PSXRecomp**, which this builds on and which is not in this repository, is under the PolyForm Noncommercial License 1.0.0 with additional permissions. The patch in `patches/` changes its code and is under its terms.
- `src/menu/fonts/`: Inter, SIL Open Font License 1.1. `src/menu/stb_truetype.h`: public domain or MIT, by Sean Barrett.

This is a fan project, not connected with or approved by the game's makers or the translators. The pictures above show the game, which belongs to its owners.
