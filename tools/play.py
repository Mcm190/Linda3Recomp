#!/usr/bin/env python3
"""Plays the built game in a window from a list of button presses, takes pictures and counts interpreted code.

  play.py OUTDIR --until 6000 [--every 300] [--press FRAME:BUTTON[+BUTTON][:HOLD] ...] [--mash FROM:TO:STEP:BUTTON ...]

Frames are the console's (60 a second). OUTDIR gets NNNNNN.png, run.log and stats.json. Exit code 1: the game stopped early.
"""
import argparse
import json
import os
import shutil
import socket
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUTTONS = {"select": 0, "l3": 1, "r3": 2, "start": 3, "up": 4, "right": 5, "down": 6, "left": 7, "l2": 8, "r2": 9,
           "l1": 10, "r1": 11, "triangle": 12, "circle": 13, "cross": 14, "square": 15}


def mask(names):
    value = 0xFFFF
    for name in names.split("+"):
        value &= ~(1 << BUTTONS[name])
    return value


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def call(port, cmd, timeout=20, **args):
    with socket.create_connection(("127.0.0.1", port), timeout=timeout) as s:
        s.sendall((json.dumps({"cmd": cmd, "id": 1, **args}) + "\n").encode())
        data = b""
        while chunk := s.recv(1 << 16):
            data += chunk
            try:
                return json.loads(data)
            except ValueError:
                pass
    raise ConnectionError(f"no answer to {cmd}: {data[:200]!r}")


def events(options):
    todo = []
    for spec in options.press:
        parts = spec.split(":")
        todo.append((int(parts[0]), parts[1], int(parts[2]) if len(parts) > 2 else 4))
    for spec in options.mash:
        first, last, step, button = spec.split(":")
        todo += [(frame, button, 4) for frame in range(int(first), int(last), int(step))]
    return sorted(todo)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("out", type=Path)
    p.add_argument("--exe", type=Path)
    p.add_argument("--config", type=Path, default=ROOT / "game.toml")
    p.add_argument("--disc", type=Path, default=ROOT / "disc/linda3.cue")
    p.add_argument("--until", type=int, required=True)
    p.add_argument("--every", type=int, default=300)
    p.add_argument("--press", action="append", default=[])
    p.add_argument("--mash", action="append", default=[])
    p.add_argument("--seconds", type=float, default=60)
    p.add_argument("--saves", type=Path, help="folder with memory cards (default: empty cards in OUTDIR)")
    p.add_argument("--arg", action="append", default=[])
    p.add_argument("--headless", action="store_true", help="no window, no sound, as fast as it goes (for build servers)")
    p.add_argument("--load", type=int, help="start from this quick save (frames then count from there)")
    p.add_argument("--keep", type=int, help="make this quick save at the end")
    p.add_argument("--turbo", action="store_true", help="keep the window but run faster than real time")
    o = p.parse_args()
    out = o.out.resolve()
    shutil.rmtree(out, ignore_errors=True) if (out / "run.log").exists() else None
    out.mkdir(parents=True, exist_ok=True)
    exe = o.exe or next(f for f in sorted((ROOT / "build").iterdir()) if f.is_file() and os.access(f, os.X_OK) and "ecomp" in f.name)
    saves = (o.saves or out / "saves").resolve()
    saves.mkdir(exist_ok=True)
    port, todo, stats, ended = free_port(), events(o), {}, "until"
    env = dict(os.environ, PSX_DEBUG_SERVER="1")
    if o.headless:
        env["SDL_AUDIO_DRIVER"] = "dummy"
        o.arg.insert(0, "--headless")
    with open(out / "run.log", "wb") as log:
        game = subprocess.Popen([exe.resolve(), "--no-launcher", "--game", o.config.resolve(), "--disc", o.disc.resolve(),
                                 "--memcard-dir", saves, "--debug-port", str(port), *o.arg],
                                cwd=out, env=env, stdout=log, stderr=log, stdin=subprocess.DEVNULL)
        try:
            limit, frame, shot = time.time() + o.seconds, 0, 0
            fast = not o.turbo
            base = 0
            if o.load is not None:
                while time.time() < limit and not base:
                    try:
                        if call(port, "frame")["frame"] > 260:
                            print(json.dumps(call(port, "savestate", op="load", slot=o.load)))
                            time.sleep(1)
                            print(json.dumps(call(port, "savestate_status")))
                            base = call(port, "frame")["frame"]
                    except (OSError, KeyError):
                        time.sleep(0.2)
            while frame < o.until:
                if game.poll() is not None or time.time() > limit:
                    ended = f"exit {game.returncode}" if game.returncode is not None else "time limit"
                    break
                try:
                    frame = call(port, "frame")["frame"] - base
                except (OSError, KeyError):
                    time.sleep(0.2)
                    continue
                if not fast:
                    fast = call(port, "turbo", enabled=1).get("ok", False)
                while todo and todo[0][0] <= frame:
                    _, names, hold = todo.pop(0)
                    call(port, "press", buttons=f"0x{mask(names):04X}", frames=hold)
                if frame >= shot:
                    call(port, "present_shot", path=str(out / f"{frame:06d}.png"))
                    shot = frame + o.every
                time.sleep(0.002)
            if game.poll() is None:
                if o.keep is not None:
                    print(json.dumps(call(port, "savestate", op="save", slot=o.keep)))
                    time.sleep(1)
                    print(json.dumps(call(port, "savestate_status")))
                for name in ("dirty_ram_stats", "dirty_ram_unsupported", "dispatch_stats"):
                    try:
                        stats[name] = call(port, name)
                    except (OSError, ValueError) as error:
                        stats[name] = str(error)
                try:
                    call(port, "quit")
                except OSError:
                    pass
                game.wait(15)
        finally:
            if game.poll() is None:
                game.kill()
    stats.update(ended=ended, frame=frame, exit=game.returncode)
    (out / "stats.json").write_text(json.dumps(stats, indent=1))
    print(json.dumps({k: stats[k] for k in ("ended", "frame", "exit")}))
    return ended != "until"


if __name__ == "__main__":
    sys.exit(main())
