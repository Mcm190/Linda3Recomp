# Linda³ Again Recompiled 

**Linda³ Again** (PlayStation, 1997) in English, as a native program for Linux and Windows. This is a static recompilation, not an emulator with the game inside: all of the game's code, and the code of its English fan translation, is translated to C ahead of time and compiled for your PC, from your own disc image.

![The launcher](docs/images/launcher-ready.jpg)

**[Download version 1.0.0](https://github.com/Mcm190/Linda3Recomp/releases/latest)**: an AppImage for Linux, a zip for Windows.

**No game code or data is in this repository or in the downloads.** You need your own copy of the game.

## The exact version needed

**Linda³ Again for the PlayStation, Japan, SCPS-10039, with the English fan translation v0.95.9 already applied.** It has to be exactly this. The untranslated Japanese disc, another version of the translation, and the PC Engine and Saturn games will not work.

| | |
|---|---|
| Format | `.bin` + `.cue`, one track, 2352 bytes a sector (not `.iso` or `.chd`) |
| Size of the `.bin` | 733,026,672 bytes |
| CRC-32 | `6a972dbb` |
| MD5 | `10b44bffbbbc19fc43936389c65a5d40` |
| SHA-1 | `31a56875d449c0ed89cf0d766d7777a5b95b7219` |

The launcher checks the image for you and says what is wrong if it is another one. 

## Playing

1. **Linux:** download the `.AppImage`, make it executable (`chmod +x`) and start it. It needs glibc 2.38 or newer (Ubuntu 24.04, Fedora 39, and later).
   **Windows:** unpack the `.zip` into a folder of its own and start `Linda3Recomp.exe`. Windows may warn that it does not know the program, because it is not signed.
2. Choose your disc image and a folder for the game, then **Build the game**. This happens once and takes about a minute. Nothing else has to be installed.
3. **Play.** Keep the disc image where it is: the game reads its pictures, sounds and movies from it.

| | |
|---|---|
| ![Choosing the disc](docs/images/launcher-empty.jpg) | ![Building: the animals board two by two](docs/images/launcher-build.jpg) |

Everything else is in the menu inside the game: **Escape, F1, or both stick buttons (L3 + R3)**.

### Controls

| PlayStation | Keyboard | Xbox controller | In the game |
|---|---|---|---|
| Directions | Arrow keys | D-pad | Walk, choose |
| Circle | Z | B | Confirm, talk |
| Cross | X | A | Cancel |
| Triangle | S | Y | Game menu |
| Square | A | X | Navi System |
| L1 | Q | LB | |
| R1 | W | RB | Animal Bible |
| L2 / R2 | E / R | LT / RT | |
| Start | Enter | Start | Set up camp |
| Select | Backspace | Back | Text speed and other settings of the game |

A WASD layout is ready-made too, and every key and button can be changed. The controller only plays while the game's window is in front, unless you turn on "Works in the background".

### Saving

The game saves to its memory card, for example by telephone: *Save game* is its first choice, and there is one in the kitchen where scenario A begins. The cards are the usual `.mcd` files in the game folder's `saves`, and the menu can back them up. Quick saves are an extra: they work anywhere, but can stop working after an update, so save in the game too.

### RecompLauncher

This repository has a [`recomplauncher.json`](recomplauncher.json), so [RecompLauncher](https://recomplauncher.com) can install the game, build it from your disc and change the main options before it starts. It is not needed.

## Screenshots

| | |
|---|---|
| ![The overworld in the rain](docs/images/overworld.jpg) | ![The Ark](docs/images/ark.jpg) |
| ![OzSAT](docs/images/ozsat.jpg) | ![The rose garden](docs/images/rose-garden.jpg) |
| ![A battle against a Madam Rose](docs/images/battle.jpg) | ![The doctor has advice](docs/images/dialogue.jpg) |
| ![A movie with English subtitles](docs/images/movie-subtitles.jpg) | ![A movie](docs/images/movie.jpg) |
| ![Nebul](docs/images/rocket.jpg) | ![The factory](docs/images/factory.jpg) |
| ![Eterna, with its lights on](docs/images/eterna.jpg) | ![Snow](docs/images/snow.jpg) |
| ![A pyramid in East Eden](docs/images/pyramid.jpg) | ![A shrine](docs/images/shrine.jpg) |
| ![Among the hills of the south](docs/images/oasis.jpg) | ![The forest from above](docs/images/overworld-forest.jpg) |
| ![A park](docs/images/park.jpg) | ![A town](docs/images/town.jpg) |
| ![At home](docs/images/home.jpg) | ![A hospital ward](docs/images/hospital.jpg) |

### PC options

Up to 4K, window or full screen, VSync, volume, keyboard, controller, quick saves and memory cards.

| | |
|---|---|
| ![Display options](docs/images/options-display.jpg) | ![Keyboard options](docs/images/options-keyboard.jpg) |
| ![Controller options](docs/images/options-controller.jpg) | ![Saves: quick saves and memory cards](docs/images/options-saves.jpg) |

### Stretch to 16:9

The game is made for 4:3 and stays that way unless you turn this on. It widens the finished picture, movies too.

![The Ark, stretched to 16:9](docs/images/stretch-ark.jpg)

![Nebul, stretched to 16:9](docs/images/stretch-rocket.jpg)

| | |
|---|---|
| ![The overworld, stretched to 16:9](docs/images/stretch-overworld.jpg) | ![The graveyard, stretched to 16:9](docs/images/stretch-graveyard.jpg) |
| ![OzSAT, stretched to 16:9](docs/images/stretch-ozsat.jpg) | ![A movie, stretched to 16:9](docs/images/stretch-movie.jpg) |

## What has been tested

- Every one of the game's 413 areas has been visited by a tool that takes pictures of each room, and the movies have been played, to find drawing faults and crashes.
- Played through: the openings of all three scenarios, the first town, a battle lost and one won (with the enemy weakened for the test), saving to the memory card and loading it again, the options menu, 4K and full screen.
- The AppImage on Linux, and the Windows program under Proton. **It has not been tried on a real Windows PC yet**, and nobody has played it from start to end. If something goes wrong, please open an issue and add the files from the game folder's `logs`.

**How static is it?** The game's code runs natively. The one exception is four instructions that the game itself writes into the console's interrupt handler while it runs; those are interpreted, about 0.01% of all instructions. The PlayStation's graphics, sound, CD and movie chips are hardware, not code, so PSXRecomp imitates them.

## Building from source

Players don't need any of this. On Linux, with a C and C++ compiler, CMake, Ninja, Python 3, Git, curl and the development packages in [`tools/ubuntu_packages.sh`](tools/ubuntu_packages.sh):

```
tools/build_launcher.sh linux        # build/launcher-linux/app: downloads what it needs, checked by SHA-256
tools/build_launcher.sh windows      # build/launcher-windows/app: the same for Windows, built on Linux
tools/build_release.sh --container linux 1.0.0 dist      # the packages, made in a clean Ubuntu 24.04 (needs podman)
```

`LINDA3_APP="$PWD/build/launcher-linux/app/Linda3Recomp" python3 -m unittest discover -s tests` runs the tests; those of the launcher need your disc as `disc/linda3.cue`. `tools/smoke.py`, `tools/menu_keys.py` and `tools/tour.py` play the built game and take pictures. [Design](docs/DESIGN.md) and [game internals](docs/GAME-INTERNALS.md) have the details.

## Licence

This project's own code is under the [GNU GPL v3](LICENSE). Not covered by it:

- **PSXRecomp**, which this builds on and which is not in this repository, is under the PolyForm Noncommercial License 1.0.0 with additional permissions. The patches in `patches/` change its code and are under its terms. Because of it, the finished program may only be passed on free of charge.
- `src/menu/fonts/`: Inter, SIL Open Font License 1.1. `src/menu/stb_truetype.h`: public domain or MIT, by Sean Barrett.

The downloads have a `licenses` folder with the notices of everything in them.

## Credits

This is a small layer on top of a great deal of other people's work.

### The English translation

**None of this would mean much without the fan translation of Linda³ Again**, released in January 2024. The team, as their own readme names them:

- **Cargodin**: translation and localization, graphics
- **Esperknight**: head romhacker, graphics
- **Blame**: font help
- **Mono**: proofreading
- **Mr. Nobody**: video editing
- **Gwendolyn, MatatabiMitsu, Radicaldreamerr**: playtesting
- Their special thanks: **Aria, Hilltop, Yuvi**

They brought a game that had never left Japan to everyone else, and there is [an interview about how](https://www.readonlymemo.com/linda-cube-again-explained-fan-translation-interview). The translation is theirs and is not included here; please get it from them, and never pay for it.

### The game

**Linda³ Again** was made by **Alfa System** and published by Sony Computer Entertainment in 1997, after *Linda³* for the PC Engine. Director, scenario and game design: **Shoji Masuda**. Producer: Tetsuya Sasaki. Music director: Ryoko Kihara. Main programmer: Hiroshi Hasegawa. The game, its art and its music belong to their owners.

### The recompilation

- **[PSXRecomp](https://github.com/RetroPortingToolKit/psxrecomp)** by Matthew Stanley and contributors: the translator from PlayStation code to C, and the runtime that stands in for the console. The heart of this project.
- **OpenBIOS** from [PCSX-Redux](https://github.com/grumpycoders/pcsx-redux) by its authors: the free BIOS that is built in, so that nobody needs Sony's.
- Inside PSXRecomp: **rabbitizer**, **ELFIO**, **toml11**, **{fmt}**, **json11**, **xxHash**, **libchdr**, **libwebp**, **libjuice**, **stb_image**, **TinyCC**, the **OpenXR SDK**, AMD's **FidelityFX FSR 1**, and retcomm-rbengine.

### Tools and libraries

- **[Zig](https://ziglang.org)**, with **LLVM**, Clang and LLD: the compiler that comes along and builds the game on your PC. **mingw-w64** and **[llvm-mingw](https://github.com/mstorsjo/llvm-mingw)** by Martin Storsjö for Windows.
- **[SDL](https://libsdl.org)** by Sam Lantinga and contributors, **zlib** by Jean-loup Gailly and Mark Adler, **stb_truetype** by Sean Barrett, and the typeface **[Inter](https://rsms.me/inter/)** by Rasmus Andersson.
- **[AppImage](https://appimage.org)** for the Linux package.

This is a fan project. It is not connected with or approved by Alfa System, Sony, PSXRecomp or the translators. The pictures above show the game, which belongs to its owners.
