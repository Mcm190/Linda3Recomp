"""Needs no game data: builds tiny disc images and reads them back."""
import hashlib
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import linda3disc as d


def record(name, where, size, folder=False):
    body = bytearray(33 + len(name) + (len(name) + 1) % 2)
    body[0] = len(body)
    struct.pack_into("<I", body, 2, where)
    struct.pack_into("<I", body, 10, size)
    body[25], body[32] = 2 if folder else 0, len(name)
    body[33:33 + len(name)] = name
    return bytes(body)


def image(files):
    sectors = {16: bytearray(2048), 17: bytearray(2048)}
    sectors[16][1:6] = b"CD001"
    sectors[16][156:156 + 34] = record(b"\0", 17, 2048, True)
    listing, at = record(b"\0", 17, 2048, True) + record(b"\1", 17, 2048, True), 18
    for name, data in files.items():
        listing += record(name.encode() + b";1", at, len(data))
        for i in range(0, len(data), 2048):
            sectors[at] = data[i:i + 2048]
            at += 1
    sectors[17][:len(listing)] = listing
    return b"".join(d.SYNC + bytes(12) + bytes(sectors.get(n, b"")).ljust(2048, b"\0") + bytes(280) for n in range(at))


class Tests(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.programs = dict(d.PROGRAMS)
        self.addCleanup(lambda: d.PROGRAMS.update(self.programs))

    def disc(self, files):
        path = Path(self.dir.name) / "a.bin"
        path.write_bytes(image(files))
        opened = d.Disc(path)
        self.addCleanup(opened.file.close)
        return opened

    def test_reads_files_across_sectors(self):
        data = bytes(range(256)) * 20
        d.PROGRAMS["SUBTITLE.DAT"] = (len(data), hashlib.sha256(data).hexdigest())
        self.assertEqual(self.disc({"SUBTITLE.DAT": data}).program("SUBTITLE.DAT"), data)

    def test_cue(self):
        cue = Path(self.dir.name) / "a.cue"
        cue.write_text('FILE "a.bin" BINARY\n  TRACK 01 MODE2/2352\n')
        self.assertEqual(d.image_path(cue).name, "a.bin")

    def test_refusals(self):
        for files, name in (({}, d.SERIAL), ({d.SERIAL: b"x"}, "SUBTITLE.DAT"), ({d.SERIAL: b"x"}, d.SERIAL)):
            with self.assertRaises(d.DiscError) as caught:
                self.disc(files).program(name)
            self.assertEqual(caught.exception.code, 3)
        bad = Path(self.dir.name) / "bad.bin"
        bad.write_bytes(b"not a disc" * 9000)
        with self.assertRaises(d.DiscError) as caught:
            d.Disc(bad)
        self.assertEqual(caught.exception.code, 2)


if __name__ == "__main__":
    unittest.main()
