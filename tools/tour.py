#!/usr/bin/env python3
"""Visits areas of the game directly and takes pictures: for finding drawing faults without playing there.

  tour.py OUTDIR --load SLOT --saves DIR [--exe FILE] [--config FILE] [--windows N] all|movies|FIRST-LAST|AREA|movie:N ...

Starts from a quick save made in the field, then has the game change area the way its own doors do (docs/GAME-INTERNALS.md, "Areas").
Areas are numbered as in LINDA.MIC's index. The player is put into each of an area's camera rooms, and into several places of a large
one. OUTDIR/AAA_N.png are the pictures, movies are MNN_SSS.png; OUTDIR/tour.jsonl has what happened: "flicker" is how much the picture jumped between frames that follow each other, "dark" a picture that is nearly black.
"stores" are camera rooms that only hold spare pictures of doors: no player gets there, and they are left out.
A copy that stops answering is started again. Needs Pillow and numpy.
"""
import argparse, contextlib, json, os, shutil, struct, subprocess, sys, threading, time
from pathlib import Path

import numpy
from PIL import Image

sys.path.insert(0, str(Path(__file__).parent))
import linda3disc, play

TASKS, TASK_COUNT, CHANGE_AREA = 0x801F1F28, 0x800B9180, 0x8002F208
AREA, AREA_BASE, ENTRANCE, RESUME, START = 0x800B9464, 0x800B9514, 0x800B94E4, 0x800B8E1C, 0x800B8D08
BLOCK, AREA_TABLE = 0x800B9330, 0x801E9F58
ROOMS, ROOM_COUNT, ROOM = 0x800B903C, 0x800B936C, 0x800B915C  # five bytes each: area, left, top, right, bottom in tiles
CAMERA, BOUNDS, FOLLOWED_X, FOLLOWED_Y, FOLLOWED = 0x800C2348, 0x800B9244, 0x800B8FC4, 0x800B8FCC, 0x800B951C
PLACE_X, PLACE_Y = 0x800BC6C4, 0x800BC860  # of each person, in quarter tiles
BLOCKS, BLOCKS_WAITING = 0x800BC0F8, 0x801FBC6C  # which 16 x 16 tile pieces of the map are in memory
SOUND_DONE, SOUND_PLAYS, WAIT_FOR_SOUND = 0x800BFEEB, 0x800B8DAC, 0x80068BDC  # of the voices streamed from the disc
MAP = 0x800B9430  # four layers of 64 x 64 tiles, which wrap around
# A hidden copy is silent, and leaves the controller alone: the framework reads it in the background too, so another game being played would move the player.
QUIET = {"SDL_AUDIO_DRIVER": "dummy", "SDL_AUDIODRIVER": "dummy", "SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT": "0x0000/0x0000", "SDL_JOYSTICK_HIDAPI": "0"}
MOVIES = range(1, 25)  # 23 is the second part of the file of 3


def disc_areas():
    disc = linda3disc.Disc(play.ROOT / "disc/linda3.cue")
    first, size = disc.files["LINDA.MIC"]
    index = b"".join(disc.sector(first + i) for i in range(6))
    entries = {i: struct.unpack_from("<4I", index, i * 16) for i in range(768)}
    return {i: e for i, e in entries.items() if e[1] and (e[0] + e[1]) * 2048 <= size}


class Game:
    def __init__(self, options, saves, name):
        self.o, self.port = options, play.free_port()
        self.log = open(options.out / f"run{name}.log", "ab")
        self.process = subprocess.Popen(
            [options.exe.resolve(), "--no-launcher", "--game", options.config.resolve(), "--disc", play.ROOT / "disc/linda3.cue",
             "--memcard-dir", saves, "--debug-port", str(self.port)] + ["--hidden-window"] * options.hidden,
            cwd=options.out, env=dict(os.environ, PSX_DEBUG_SERVER="1", PSX_OVERLAY="0", **(QUIET if options.hidden else {})), stdout=self.log, stderr=self.log)
        end = time.time() + 40
        while time.time() < end:
            try:
                if self("frame")["frame"] >= 260: break
            except (OSError, KeyError, ValueError): pass
            time.sleep(0.1)
        self.reset()
        table = self.read(self.word(ROOMS), self.word(ROOM_COUNT) * 5)
        self.rooms = [tuple(table[i:i + 5]) for i in range(0, len(table), 5)]

    def __call__(self, command, /, **k): return play.call(self.port, command, timeout=6, **k)
    def read(self, at, size):
        for _ in range(3):
            answer = self("read_ram", addr=hex(at), len=size)
            if "hex" in answer: return bytes.fromhex(answer["hex"])
            time.sleep(0.05)
        raise ValueError(f"read_ram {at:#x}: {answer}")
    def word(self, at): return struct.unpack("<I", self.read(at, 4))[0]
    def write(self, at, data): return self("write_bulk", addr=hex(at), hex=data.hex())

    def frames(self, n, limit=15):
        start, end = self("frame")["frame"], time.time() + limit
        while self("frame")["frame"] < start + n:
            if time.time() > end or self.process.poll() is not None: raise TimeoutError("no new frames")
            time.sleep(0.03)

    def reset(self):
        """Back to the quick save, so that nothing is left over from the area before."""
        before = self("savestate_status")["generation"]
        self("savestate", op="load", slot=self.o.load)
        end = time.time() + 10
        while True:
            status = self("savestate_status")
            if status["generation"] != before and not status["pending"]: break
            if time.time() > end: raise TimeoutError("the quick save did not load")
            time.sleep(0.03)
        if not status["last_ok"]: raise ValueError("the quick save does not fit this build: make a new one")
        if self.read(SOUND_DONE, 1) == self.read(SOUND_PLAYS, 1) == b"\0":
            # Saved after an area change cut a voice off: that scene must stay frozen, but nothing later may wait for the same voice.
            with self.held():
                for i in range(min(self.word(TASK_COUNT), 64)):
                    if self.word(TASKS + i * 16) == WAIT_FOR_SOUND: self.write(TASKS + i * 16, bytes(4))
                self.write(SOUND_DONE, b"\1")
        self.frames(10)

    def go(self, area, entry, movie=0):
        for _ in range(100):  # two changes at once make the game unpack rubbish over its own memory
            with self.held():  # the game must not touch its list of tasks between reading and writing it
                if not self.busy(): return self.change(area, entry, movie)
            self.frames(5)
        raise TimeoutError("an area change that never ends")

    @contextlib.contextmanager
    def held(self):
        self("host_pause", on=1)
        try: yield
        finally: self("host_pause", on=0)

    def change(self, area, entry, movie):
        number = area & 0xFF
        self.write(AREA_TABLE + number * 8, struct.pack("<HHI", entry[0], entry[1], entry[3]))
        base = max(room[0] for room in self.rooms if room[0] <= number)  # one without rooms is the map before it in another season or state
        self.write(BLOCK, struct.pack("<I", area >> 8))
        count = self.word(TASK_COUNT)
        tasks = self.read(TASKS, count * 16)
        free = next((i for i in range(count) if tasks[i * 16:i * 16 + 4] == bytes(4)), count)
        for at, data in ((AREA_BASE, struct.pack("<H", number - base)), (AREA, struct.pack("<H", base)), (ENTRANCE, struct.pack("<i", -0x48)),
                         (RESUME, bytes(4)), (START, bytes(1))):
            self.write(at, data)
        self.write(TASKS + free * 16, struct.pack("<4I", CHANGE_AREA, 0, movie, 0))
        if free == count: self.write(TASK_COUNT, struct.pack("<I", count + 1))
        return free

    def stand(self, index, x, y):
        """Puts the player and the camera at a tile of a camera room, as FUN_80030060 does."""
        _, left, top, right, bottom = self.rooms[index]
        person = self.word(FOLLOWED)
        self.write(PLACE_X + person * 2, struct.pack("<H", x * 4)); self.write(PLACE_Y + person * 2, struct.pack("<H", y * 4))
        self.write(FOLLOWED_X, struct.pack("<H", x * 16)); self.write(FOLLOWED_Y, struct.pack("<H", y * 16))
        self.write(ROOM, struct.pack("<I", index))
        limits = left * 16, top * 16, (right + 1) * 16, (bottom + 1) * 16
        self.write(BOUNDS, struct.pack("<4H", *limits))
        view = [max(low, min(at, high - size)) for at, low, high, size in ((x * 16 - 0x98, limits[0], limits[2], 320), (y * 16 - 0x80, limits[1], limits[3], 240))]
        self.write(BLOCKS, b"\xff" * 32); self.write(BLOCKS_WAITING, bytes(16))
        self.write(CAMERA, struct.pack("<2h4H", *view, 0xF060, 0xF060, 0xE0C0, 0xE0C0))  # the last four have both tile lists made again

    def empty(self):
        """The share of the screen without any tile. The game never clears the screen, so old pictures stay there."""
        at = self.word(MAP)
        tiles = numpy.frombuffer(b"".join(self.read(at + i * 0x1000, 0x1000) for i in range(8)), "<u2").reshape(4, 64, 64)
        x, y = (v >> 4 for v in struct.unpack("<2H", self.read(CAMERA, 4)))
        seen = tiles[:, [(y + j) % 64 for j in range(15)]][:, :, [(x + i) % 64 for i in range(20)]]
        return float((seen & 0xFFF0 == 0).all(0).mean())

    def busy(self): return struct.pack("<I", CHANGE_AREA) in [self.read(TASKS + i * 16, 4) for i in range(min(self.word(TASK_COUNT), 64))]

    def shot(self, path):
        seq = self("present_shot_seq")["seq"]
        self("present_shot", path=str(path))
        for _ in range(200):
            if self("present_shot_seq")["seq"] != seq:
                with Image.open(path) as picture: small = picture.convert("RGB").resize((640, 480), Image.BOX)
                path.unlink()
                return small
            time.sleep(0.01)
        raise TimeoutError("no picture")

    def close(self):
        try: self("quit"); self.process.wait(6)
        except Exception: self.process.kill(); self.process.wait()


def places(room, most):
    """Up to `most` tiles spread over a camera room, a screen (20 x 15) or more apart."""
    _, left, top, right, bottom = room
    across, down = max(1, min(4, (right - left + 1) // 20)), max(1, min(4, (bottom - top + 1) // 15))
    while across * down > most: across, down = (across - 1, down) if across >= down else (across, down - 1)
    return [(left + (2 * i + 1) * (right - left + 1) // (2 * across), top + (2 * j + 1) * (bottom - top + 1) // (2 * down)) for j in range(down) for i in range(across)]


def enter(game, o, area, entry, note):
    game.reset()
    game.go(area, entry)
    end = time.time() + 14
    while game.busy():
        if time.time() > end: note["slow"] = True; break
        time.sleep(0.05)
    game.frames(o.settle)


def visit(game, o, area, entry, note):
    enter(game, o, area, entry, note)
    base = game.word(AREA) & 0xFFFF
    rooms = [(None, None)] + [(i, p) for i, room in enumerate(game.rooms) if room[0] == base for p in places(room, o.places)]
    note.update(rooms=len({i for i, _ in rooms}) - 1, flicker=0.0, dark=0, worst=None)
    for n, (index, place) in enumerate(rooms):
        for again in range(4):  # the move can come while the game unpacks a piece of the map: only what stays is a fault
            if index is not None:
                with game.held(): game.stand(index, *place)
                game.frames(o.gap)
                if game.empty() > 0.05: break  # not a place: maps keep the pictures of their opening doors in such "rooms"
            pictures = [game.shot(o.out / f"{area:03}.tmp.png") for _ in range(3)]
            arrays = [numpy.asarray(p, dtype=numpy.int16) for p in pictures]
            flicker = round(max(float(numpy.abs(a - b).mean()) for a, b in zip(arrays, arrays[1:])), 1)
            if flicker < 10 or index is None: break
            note["again"] = note.get("again", 0) + 1
        if index is not None and game.empty() > 0.05: note.setdefault("stores", []).append(n); continue
        pictures[-1].save(o.out / f"{area:03}_{n:02}.png")
        if n and flicker > note["flicker"]: note["flicker"], note["worst"] = flicker, n
        note["dark"] += bool(arrays[-1].mean() < 4)
        if (game.word(AREA) & 0xFFFF) != base or game.busy():  # the place is a door
            note.setdefault("doors", []).append(n)
            game.frames(150)  # or a monster was there: show the fight
            game.shot(o.out / f"{area:03}.tmp.png").save(o.out / f"{area:03}_{n:02}after.png")
            enter(game, o, area, entry, note)
    note["pictures"] = len(rooms) - len(note.get("stores", []))


def watch(game, o, movie, areas, note):
    game.go(516, areas[516], movie)
    count, end = 0, time.time() + 420
    time.sleep(1.0)
    while game.busy() and time.time() < end:
        game.shot(o.out / f"m{movie}.tmp.png").save(o.out / f"M{movie:02}_{count:03}.png")
        count += 1
        time.sleep(o.every)
    note["pictures"] = count


def work(o, jobs, name, areas, lock, notes):
    saves = o.out / f"saves{name}"
    if not saves.exists(): shutil.copytree(o.saves, saves)
    game = None
    while True:
        with lock:
            if not jobs: break
            kind, number = jobs.pop(0)
        note, start = {kind: number}, time.time()
        try:
            if game is None or game.process.poll() is not None:
                with lock: game = Game(o, saves, name)  # one after another: two copies that start together get in each other's way
            visit(game, o, number, areas[number], note) if kind == "area" else watch(game, o, number, areas, note)
        except (OSError, KeyError, ValueError, TimeoutError) as error:
            note["error"] = f"{type(error).__name__}: {error}"
            if game: note["exit"] = game.process.poll(); game.close()
            game = None
        note["seconds"] = round(time.time() - start, 1)
        with lock: print(json.dumps(note), file=notes, flush=True); print(json.dumps(note), flush=True)
    if game: game.close()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("out", type=Path); p.add_argument("what", nargs="+")
    p.add_argument("--exe", type=Path, default=play.ROOT / "build/Linda3_Again_Recompiled")
    p.add_argument("--config", type=Path, default=play.ROOT / "game.toml")
    p.add_argument("--saves", type=Path, required=True); p.add_argument("--load", type=int, required=True)
    p.add_argument("--windows", type=int, default=1); p.add_argument("--hidden", action="store_true", help="draw everything, show and play nothing")
    p.add_argument("--gap", type=int, default=24, help="frames to wait after moving"); p.add_argument("--places", type=int, default=4, help="most places in one room")
    p.add_argument("--settle", type=int, default=30, help="frames to wait in a new area")
    p.add_argument("--every", type=float, default=2.0, help="seconds between a movie's pictures")
    o = p.parse_args(); o.out = o.out.resolve(); o.out.mkdir(parents=True, exist_ok=True)
    areas, jobs = disc_areas(), []
    for w in o.what:
        if w == "all": jobs += [("area", n) for n in areas]
        elif w == "movies": jobs += [("movie", n) for n in sorted(MOVIES, key=lambda n: -linda3disc.Disc(play.ROOT / "disc/linda3.cue").files[f"_RI{3 if n == 23 else n:02}.STR"][1])]
        elif w.startswith("movie:"): jobs.append(("movie", int(w[6:])))
        else: jobs += [("area", n) for n in range(int(w.split("-")[0]), int(w.split("-")[-1]) + 1) if n in areas]
    done = [json.loads(l) for l in open(o.out / "tour.jsonl")] if (o.out / "tour.jsonl").exists() else []
    jobs = [j for j in jobs if not any(d.get(j[0]) == j[1] and "error" not in d for d in done)]  # carries on where it stopped
    lock = threading.Lock()
    with open(o.out / "tour.jsonl", "a") as notes:
        threads = [threading.Thread(target=work, args=(o, jobs, i, areas, lock, notes)) for i in range(o.windows)]
        for t in threads: t.start()
        for t in threads: t.join()


if __name__ == "__main__":
    main()
