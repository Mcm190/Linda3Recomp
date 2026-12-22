#!/usr/bin/env python3
"""Starts the program that is shipped, plays the opening from button presses and checks it.

  smoke.py OUTDIR --data GAME_FOLDER --rom DISC.cue [--until 3000] [--every 300] [--press FRAME:BUTTON ...] [--mash FROM:TO:STEP:BUTTON ...] [--show] -- PROGRAM [ARGUMENTS...]

PROGRAM is Linda3Recomp, the AppImage, or Proton with the .exe (see docs/DESIGN.md). The window stays hidden, silent and without
controllers unless --show is given. OUTDIR gets pictures, run.log and result.json. Exit code 1: something is wrong.
"""
import argparse
import json
import os
import subprocess
import sys
import time
from pathlib import Path

import play

QUIET = {"SDL_AUDIO_DRIVER": "dummy", "SDL_AUDIODRIVER": "dummy", "SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT": "0x0000/0x0000", "SDL_JOYSTICK_HIDAPI": "0"}


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("out", type=Path)
    p.add_argument("--data", required=True)
    p.add_argument("--rom", required=True)
    p.add_argument("--until", type=int, default=3000)
    p.add_argument("--every", type=int, default=300)
    p.add_argument("--press", action="append", default=[])
    p.add_argument("--mash", action="append", default=[])
    p.add_argument("--picture-prefix", default="", help="before the picture's path as the program sees it, for example Z: under Proton")
    p.add_argument("--state", action="store_true", help="also make and load a quick save")
    p.add_argument("--show", action="store_true")
    p.add_argument("--seconds", type=float, default=120)
    p.add_argument("program", nargs="+")
    o = p.parse_args()
    o.out.mkdir(parents=True, exist_ok=True)
    out, port, todo, wrong, result = o.out.resolve(), play.free_port(), play.events(o), [], {}
    command = [*o.program, "--no-launcher", "--data", o.data, f"--rom={o.rom}", "--debug-port", str(port)] + ["--hidden-window"] * (not o.show)
    start = time.time()
    with open(out / "run.log", "wb") as log:
        game = subprocess.Popen(command, env=dict(os.environ, PSX_DEBUG_SERVER="1", **({} if o.show else QUIET)), stdout=log, stderr=log, stdin=subprocess.DEVNULL)
        try:
            frame, shot = -1, 0
            while frame < o.until:
                if game.poll() is not None or time.time() - start > o.seconds:
                    wrong.append(f"stopped at frame {frame}: exit code {game.poll()}")
                    break
                try:
                    now = play.call(port, "frame", timeout=5)["frame"]
                except (OSError, KeyError):
                    time.sleep(0.1)
                    continue
                if frame < 0: result["seconds to start"] = round(time.time() - start, 1)
                frame = now
                while todo and todo[0][0] <= frame:
                    _, names, hold = todo.pop(0)
                    play.call(port, "press", buttons=f"0x{play.mask(names):04X}", frames=hold)
                if frame >= shot:
                    play.call(port, "present_shot", path=o.picture_prefix + str(out / f"{frame:06d}.png"))
                    shot = frame + o.every
                time.sleep(0.005)
            if not wrong:
                if o.state:
                    for op in ("save", "load"):
                        before = play.call(port, "savestate_status")["generation"]
                        play.call(port, "savestate", op=op, slot=9)
                        for _ in range(100):
                            status = play.call(port, "savestate_status")
                            if status["generation"] != before and not status["pending"]: break
                            time.sleep(0.05)
                        if not status["last_ok"]: wrong.append(f"quick {op} failed")
                stats = play.call(port, "dirty_ram_stats")
                result["interpreter"] = {k: v for k, v in stats.items() if isinstance(v, int)}
                first, t = play.call(port, "frame")["frame"], time.time()
                time.sleep(3)
                result["frames a second"] = round((play.call(port, "frame")["frame"] - first) / (time.time() - t), 1)
                try: play.call(port, "quit")
                except OSError: pass
                try: game.wait(20)
                except subprocess.TimeoutExpired: wrong.append("does not quit")
                if game.returncode: wrong.append(f"exit code {game.returncode} at the end")
        finally:
            if game.poll() is None: game.kill()
    result.update(frame=frame, wrong=wrong)
    (out / "result.json").write_text(json.dumps(result, indent=1))
    print(json.dumps(result))
    return bool(wrong)


if __name__ == "__main__":
    sys.exit(main())
