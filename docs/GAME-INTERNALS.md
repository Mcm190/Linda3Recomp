# Game internals

Facts about Linda3 Again (English v0.95.9), read in its code and checked while it runs where the text says so.

## Code

| What | Where | Entry points |
|---|---|---|
| `SCPS_100.39`, main program | 0x80011000-0x800B9000, starts at 0x80013118 | 1013 found by direct calls; more are reached through pointers |
| code in it | 0x80013000-0x80093680, then data | |
| the translation's jumps | 0x800B82A0-0x800B8428, at the end of the data | 13 calls from the game |
| `LINDA/SUBTITLE.DAT`, the translation's module | 0x801D3800, 0xD5D0 bytes | 19 called from the main program |

The loader at 0x800B82A0 reads `SUBTITLE.DAT` to 0x801D3800, called from the start-up code at 0x8001677C. Its address never changes, so it can be translated ahead of time like the main program.

`LINDA.PAC` (425 files: sprites, pictures, music) and `LINDA.MIC` contain no `jr ra`, so no uncompressed code. Compressed code in `LINDA.MIC` is not ruled out; running with the interpreter forbidden will show it.

## Pictures

- No GTE instruction in the code: the game has no 3D. A wider view cannot come from a wider camera.
- The field is a ring of 16-pixel tiles, 21 columns (336 pixels) by 16 rows, on maps 64 tiles wide. Seen in 0x8002A708, which adds a column when the camera moves: at the camera's tile going left, at the camera's tile + 20 going right.
- The camera's position is at 0x800C2348 (x) and 0x800C234A (y), the previous one at 0x800C2350 and 0x800C2352, in pixels.
- Display set-up with 320 x 240 is in 0x80015AEC; 0x80021E68 picks 320, 512 or 640 for a picture's width.

## Found while running it

- Main loop 0x80016974: it waits at 0x80016A40 for the frame counter 0x800B8E18, which the VSync callback 0x800238B4 advances.
- Controller: started at 0x8001FA1C (InitPAD, StartPAD, ChangeClearPAD(0)); StartPAD's answer is kept at 0x800B8EC4 and 0x8001631C reads the
  controller only if it is not 0. OpenBIOS answers 0, so the game called StartPAD every frame and VBlank was lost: `linda3-pad-started` in game.toml.
- Buttons: Circle confirms. Main menu: Start, Continue (chosen at first), Prologue, Difficulty.
- The picture has two buffers, at y 0 and y 240. Tiles are drawn with a drawing offset of 376, 896 (or 1136 for the second buffer) and positions
  around -368, -800: the sum has to wrap at 11 bits, `patches/psxrecomp-sprite-offset-wrap.patch`.
- Field tiles: 4 layers of 21 x 16, one list per buffer, a texture page word and a 16 x 16 sprite for each tile (20 bytes). The map is at
  *0x800B9430: 64 x 64 halfwords, one after another for the 4 layers. The picture stays 4:3 (a stretch to 16:9 is an option), so no more
  columns are drawn.

## Areas

Used by `tools/tour.py`, which visits all of them.

- `LINDA.MIC` starts with three blocks of 256 entries: first sector, number of sectors, date, checksum (four words). 413 are used. Each is an area:
  a directory (12 letters, then the offset in the upper 24 bits), its script `PROG.BIN`, its map and tiles (`.RES`) and its people (`.OBJ`).
- 0x8004012C copies the block of the scenario group (0x800B9330: 0, 1 or 2) to 0x801E9F58, eight bytes an entry, and fills gaps from block 2.
- Changing area is the task 0x8002F208: area at 0x800B9464, plus 0x800B9514, entrance at 0x800B94E4. Tasks are 16 bytes each from 0x801F1F28, their number
  is at 0x800B9180. The third word's lowest byte is a movie to play first (`_RInn.STR`). First and last frame of each movie: 0x8009F86C, four bytes each;
  3 is only the first 577 frames of its file, and 23 is the rest of the same file.
- The overworld maps are areas 0, 6, 12, 18, 22, 26, 30, 36 and 42. The numbers between them are the same map in another season, chosen with 0x800B9514.
  Other areas without camera rooms work the same way: 122 is 121 at night, for example.
- Camera rooms: 750 entries of five bytes (area, left, top, right, bottom in tiles) at *0x800B903C. 0x80030060 finds the player's room, sets the camera's
  limits at 0x800B9244 and has both tile lists made again by writing impossible "previous" camera positions (0xF060, 0xE0C0) at 0x800C234C.
  Without that one of the two picture buffers keeps the old area's tiles, and the picture flickers between them.
- Some camera rooms are not places: they hold the pictures of opening doors, on an otherwise empty map. The game never clears the screen, so a picture taken
  there shows the last place under the doors. The map in memory is four layers of 64 x 64 tiles at *0x800B9430, wrapping around, loaded in pieces of 16 x 16.
- Rain and snow on the overworld are tiles that change every few frames, so they repeat every 16 pixels.
