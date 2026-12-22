#!/usr/bin/env python3
"""Opens the built game in a window, presses real keys and takes pictures: for checking the options menu.

  menu_keys.py OUTDIR [--exe FILE] [--saves DIR] [--load SLOT] KEY|shot:NAME|wait:SECONDS|pad:BUTTON|state ...
"""
import argparse, json, os, subprocess, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import play

p = argparse.ArgumentParser()
p.add_argument("out", type=Path); p.add_argument("steps", nargs="+")
p.add_argument("--exe", type=Path, default=play.ROOT / "build/Linda3_Again_Recompiled")
p.add_argument("--saves", type=Path); p.add_argument("--load", type=int); p.add_argument("--start", type=int, default=260)
p.add_argument("--hidden", action="store_true", help="draw everything, show and play nothing")
o = p.parse_args()
out = o.out.resolve(); out.mkdir(parents=True, exist_ok=True)
saves = (o.saves or out / "saves").resolve(); saves.mkdir(exist_ok=True)
port = play.free_port()
ok = True
with open(out / "run.log", "wb") as log:
    game = subprocess.Popen([o.exe.resolve(), "--no-launcher", "--game", play.ROOT / "game.toml", "--disc", play.ROOT / "disc/linda3.cue", "--memcard-dir", saves,
                             "--debug-port", str(port)] + ["--hidden-window"] * o.hidden, cwd=out, env=dict(os.environ, PSX_DEBUG_SERVER="1", **({"SDL_AUDIO_DRIVER": "dummy", "SDL_AUDIODRIVER": "dummy"} if o.hidden else {})), stdout=log, stderr=log)
    c = lambda n, **k: play.call(port, n, **k)
    try:
        end = time.time() + 30
        while time.time() < end and game.poll() is None:
            try:
                if c("frame")["frame"] >= o.start: break
            except (OSError, KeyError): pass
            time.sleep(0.1)
        if o.load is not None:
            print("load", c("savestate", op="load", slot=o.load)); time.sleep(1.5); print(c("savestate_status"))
        for s in o.steps:
            if game.poll() is not None: print("the game ended:", game.returncode); break
            kind, _, rest = s.partition(":")
            if kind == "shot":
                q = c("present_shot_seq")["seq"]; c("present_shot", path=str(out / f"{rest}.png"))
                for _ in range(200):
                    if c("present_shot_seq")["seq"] != q: break
                    time.sleep(0.01)
            elif kind == "wait": time.sleep(float(rest))
            elif kind == "state": print(json.dumps(c("menu_host")), c("frame")["frame"])
            elif kind == "pad": print(s, c("host_button", name=rest)["ok"]); time.sleep(0.12)
            else:
                r = c("host_key", name=s)
                if not r["ok"]: print("no such key:", s); ok = False
                time.sleep(0.12)
        if game.poll() is None: c("quit"); game.wait(10)
    finally:
        if game.poll() is None: game.kill()
print("exit", game.returncode)
sys.exit(0 if ok and game.returncode == 0 else 1)
