"""Tests of the program that is shipped, without a window. They need the disc (disc/linda3.cue) and

  LINDA3_APP="the program" python3 -m unittest tests.test_launcher        (default: build/launcher-linux/app/Linda3Recomp)

Under Proton: LINDA3_APP="proton runinprefix .../Linda3Recomp.exe" LINDA3_PREFIX=Z:
"""
import os
import shlex
import shutil
import signal
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CUE = ROOT / "disc/linda3.cue"
APP = shlex.split(os.environ.get("LINDA3_APP", str(ROOT / "build/launcher-linux/app/Linda3Recomp")))
PREFIX = os.environ.get("LINDA3_PREFIX", "")
LIBRARY = "linda3_game.dll" if PREFIX else "linda3_game.so"


@unittest.skipUnless(CUE.exists() and Path(APP[-1]).exists(), "needs the disc and the built program")
class Launcher(unittest.TestCase):
    def setUp(self):
        self.folder = Path(tempfile.mkdtemp(prefix="linda3 größe ³ ", dir=os.environ.get("TMPDIR", ROOT / "local")))
        self.addCleanup(shutil.rmtree, self.folder, True)

    def run_app(self, *args, **env):
        return subprocess.run([*APP, *map(str, args)], capture_output=True, encoding="utf-8", errors="replace", timeout=200, env=dict(os.environ, **env), cwd="/")

    def prepare(self, rom, **env):
        return self.run_app("--prepare", "--data", PREFIX + str(self.folder / "data"), f"--rom={PREFIX}{rom}", **env)

    def test_build(self):
        """The code that the launcher makes is the one that PSXRecomp's own tools make, and it is not made twice."""
        r = self.prepare(CUE, LINDA3_KEEP="1")
        self.assertEqual(r.returncode, 0, r.stdout[-500:])
        self.assertIn("progress 1.000", r.stdout)
        made = self.folder / "data/game/generated"
        for f in sorted((ROOT / "generated").glob("*.c")):
            self.assertEqual((made / f.name).read_bytes(), f.read_bytes(), f.name)
        library = self.folder / "data/game" / LIBRARY
        when = library.stat().st_mtime_ns
        self.assertEqual(self.prepare(CUE).returncode, 0)
        self.assertEqual(library.stat().st_mtime_ns, when)
        self.assertEqual((self.folder / "data/setup.log").read_text().count("image CRC-32 6a972dbb"), 1)

    def test_wrong_files(self):
        (self.folder / "text.bin").write_text("no disc" * 10000)
        (self.folder / "bad.cue").write_text('FILE "gone.bin" BINARY\n')
        for rom in (self.folder / "text.bin", self.folder / "bad.cue", self.folder / "missing.bin", ""):
            r = self.prepare(rom)
            self.assertEqual(r.returncode, 2, rom)
            self.assertIn("wrong-input game ", r.stdout)
        self.assertFalse((self.folder / "data/game").exists())

    def copy(self, change):
        image = self.folder / "copy.bin"
        source = next((CUE.parent / l.split('"')[1] for l in CUE.read_text().splitlines() if l.startswith("FILE")))
        subprocess.run(["cp", "--reflink=auto", source, image], check=True)
        with open(image, "r+b") as f: change(f)
        return image

    def test_changed_program(self):
        def change(f):  # one letter of the disc's list of files: another game
            head = f.read(40 * 2352)
            at = head.index(b"SCPS_100.39")
            f.seek(at), f.write(b"SCPS_100.38")
        r = self.prepare(self.copy(change))
        self.assertEqual(r.returncode, 3)
        self.assertIn("different game", r.stdout)

    def test_damaged_image(self):
        r = self.prepare(self.copy(lambda f: (f.seek(400_000_000), f.write(b"\0" * 64))))
        self.assertEqual(r.returncode, 5)
        self.assertIn("damaged", r.stdout)
        self.assertFalse((self.folder / "data/game" / LIBRARY).exists())

    @unittest.skipIf(PREFIX, "signals")
    def test_cancel(self):
        p = subprocess.Popen([*APP, "--prepare", "--data", self.folder / "data", f"--rom={CUE}"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        for line in p.stdout:
            if line.startswith("progress 0.3"): break
        p.send_signal(signal.SIGTERM)
        p.stdout.read(), p.stdout.close()
        self.assertEqual(p.wait(10), 4)
        time.sleep(0.3)
        self.assertEqual(sorted(f.name for f in (self.folder / "data/game").iterdir()), [])
        self.assertNotIn(str(self.folder), subprocess.run(["ps", "-eo", "args"], capture_output=True, text=True).stdout)

    @unittest.skipIf(PREFIX, "permissions")
    def test_read_only_folder(self):
        (self.folder / "data").mkdir(mode=0o500)
        r = self.prepare(CUE)
        self.assertEqual(r.returncode, 5)
        self.assertIn("Choose another folder", r.stdout)

    def test_version(self):
        self.assertIn((ROOT / "VERSION").read_text().strip(), self.run_app("--version").stdout)
        self.assertIn("--rom", self.run_app("--help").stdout)


if __name__ == "__main__":
    unittest.main()
