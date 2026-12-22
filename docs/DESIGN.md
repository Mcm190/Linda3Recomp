# Design

- **Framework:** [PSXRecomp](https://github.com/RetroPortingToolKit/psxrecomp) at `a6a2d6d3e8d397a3851fc019690ca9a6e6158b92`. PolyForm Noncommercial 1.0.0: releases have to be free. The MIT-licensed [psx-recomp](https://github.com/nicoSWD/psx-recomp) has no XA sound, memory cards or hardware renderer.
- **Completely static:** the main program and the translation's module are both translated before the game starts (`aot/overlays.json`). The framework can fall back to an interpreter for code it does not know. A release must never use it: reaching it is a bug to fix.
- **Not translated:** the graphics, sound, CD and movie chips are hardware, not game code. The framework imitates them.
- **4:3, with a stretch option:** the game is 2D and made for 4:3. "Stretch to 16:9" widens the finished picture, movies too; it is off by default.
- **The options menu and the launcher are this project's own.** The launcher only asks where the disc image is and where to build; everything else is in the menu inside the game (`src/menu/`).
- **Releases:** no game code in the repository or the downloads. The first start builds the game from the player's disc, as in the author's other recomps. PSXRecomp no longer supports that itself, so this project brings its own builder: the program is shipped without the game's code and loads it as a library. 11 functions go one way and 48 names the other, so the seam is small. Still to be written.
