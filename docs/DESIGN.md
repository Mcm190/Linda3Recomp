# Design

- **Framework:** [PSXRecomp](https://github.com/RetroPortingToolKit/psxrecomp) at `a6a2d6d3e8d397a3851fc019690ca9a6e6158b92`. PolyForm Noncommercial 1.0.0: releases have to be free. The MIT-licensed [psx-recomp](https://github.com/nicoSWD/psx-recomp) has no XA sound, memory cards or hardware renderer.
- **Static:** the main program and the translation's module are both translated before the game starts (`aot/module.json`). The framework falls back to an interpreter for code it does not know. In play, only four instructions reach it (about 0.01% of all): the game itself writes them into the BIOS's interrupt handler at 0x281C while it runs. Anything more is a bug to fix.
- **Not translated:** the graphics, sound, CD and movie chips are hardware, not game code. The framework imitates them.
- **4:3, with a stretch option:** the game is 2D and made for 4:3. "Stretch to 16:9" widens the finished picture, movies too; it is off by default.
- **The options menu and the launcher are this project's own.** The launcher only asks where the disc image is and where to build; everything else is in the menu inside the game (`src/menu/`).
- **Releases have no game code.** The program that is shipped (`launcher/`, target `linda3_app`) is the runtime without the game. On the player's PC it checks the disc, translates the code with PSXRecomp's recompiler, compiles it with Zig's Clang (in `builder/`) and links `linda3_game.so` or `.dll`. `src/game_link/` loads that and passes 11 functions on to it; the library takes what it needs from the program (Linux: `--dynamic-list`; Windows: an import library, which is why the program has to be called `Linda3Recomp.exe`).
- **The game folder** holds everything that is made or changed: `game/` (the built library), `saves/`, `logs/`, `options.ini`, `keybinds.ini`, `input.ini`. The program's own folder is only read, so it can be an AppImage.
- **What is built is checked:** the image's CRC-32 first, and afterwards a stamp of the builder's files and flags, so that an update builds again by itself.
- **RecompLauncher** uses `--prepare` (prints `progress 0.123 text`; exit codes: 2 disc unreadable, 3 another game, 4 cancelled, 5 not built) and then `--no-launcher`.

## Tests without disturbing anybody

`--hidden-window` draws without showing a window; `--headless` does not draw. On Wayland a hidden window that was made larger is only drawn in its first size, so pictures of large windows need `SDL_VIDEO_DRIVER=x11`, or a desktop of their own: `kwin_wayland --virtual --width 3840 --height 2160 --socket test`, then the game with `WAYLAND_DISPLAY=test`.

`tools/tour.py` jumps to areas without going through a door. Where the game expects one, the first picture (`_00`) shows the map from before with the new area's tiles. That is the jump's doing; the pictures of the rooms after it are right.
