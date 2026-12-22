#!/usr/bin/env python3
"""Checks a Linda3 Again disc image, takes its program files out and lists the functions in them.

  linda3disc.py check   IMAGE          is this the English fan translation, v0.95.9?
  linda3disc.py extract IMAGE OUTDIR   SCPS_100.39 (main program) and SUBTITLE.DAT (the translation's own code)
  linda3disc.py seeds   IMAGE          function addresses, for seeds/functions.txt

IMAGE is the .bin, or the .cue beside it. Exit codes: 2 unreadable, 3 another game or version.
"""
import hashlib
import struct
import sys
from pathlib import Path

SECTOR, HEADER, DATA = 2352, 24, 2048
SYNC = b"\0" + b"\xff" * 10 + b"\0"
SERIAL = "SCPS_100.39"
PROGRAMS = {  # name: (size, sha256)
    SERIAL: (690176, "e2c3a8cbd977491e472edbb7c78501ef3264780b5eff5d4c97d81740a8968b20"),
    "SUBTITLE.DAT": (54736, "668ba979596a1648030b8616a6581c682f2d8c793e72b9ed4e94621589a9bd88"),
}
EXE_BASE, EXE_ENTRY, MODULE_BASE = 0x80011000, 0x80013118, 0x801D3800
# Everything between these is code; the program's data follows, then the translation's jumps into its module.
EXE_CODE = (0x80013000, 0x80093680)
PATCH_CODE = (0x800B82A0, 0x800B8428)


class DiscError(Exception):
    def __init__(self, code, text):
        super().__init__(text)
        self.code = code


def image_path(path):
    path = Path(path)
    if path.suffix.lower() != ".cue":
        return path
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.strip().upper().startswith("FILE") and '"' in line:
            return path.parent / line.split('"')[1]
    raise DiscError(2, "This .cue names no .bin file.")


class Disc:
    def __init__(self, path):
        try:
            self.file = open(image_path(path), "rb")
        except OSError as error:
            raise DiscError(2, f"The disc image can't be opened: {error.strerror}.") from error
        volume = self.sector(16)
        if volume[1:6] != b"CD001":
            raise DiscError(2, "This isn't a PlayStation disc image.")
        self.files = {}
        self._walk(*struct.unpack_from("<I4xI", volume, 156 + 2))

    def sector(self, number):
        self.file.seek(number * SECTOR)
        raw = self.file.read(SECTOR)
        if len(raw) != SECTOR or raw[:12] != SYNC:
            raise DiscError(2, "This isn't a raw (2352 bytes a sector) disc image, or it is cut short.")
        return raw[HEADER:HEADER + DATA]

    def read(self, start, size):
        count = (size + DATA - 1) // DATA
        return b"".join(self.sector(start + i) for i in range(count))[:size]

    def _walk(self, start, size, depth=0):
        if depth > 8 or size > 1 << 20:
            raise DiscError(2, "The disc's list of files is damaged.")
        data, at = self.read(start, size), 0
        while at < size:
            length = data[at]
            if length == 0:
                at = (at // DATA + 1) * DATA
                continue
            where, bytes_ = struct.unpack_from("<I4xI", data, at + 2)
            name = data[at + 33:at + 33 + data[at + 32]]
            if name not in (b"\0", b"\1"):
                if data[at + 25] & 2:
                    self._walk(where, bytes_, depth + 1)
                else:
                    self.files[name.decode("latin-1").split(";")[0]] = (where, bytes_)
            at += length

    def program(self, name):
        size, digest = PROGRAMS[name]
        if name not in self.files:
            if name == SERIAL:
                raise DiscError(3, "That's a different game. This needs Linda3 Again (English v0.95.9), SCPS-10039.")
            raise DiscError(3, "That's the Japanese disc. This needs the English fan translation, v0.95.9.")
        data = self.read(*self.files[name]) if self.files[name][1] == size else b""
        if hashlib.sha256(data).hexdigest() != digest:
            raise DiscError(3, "That's another version of the disc. This needs Linda3 Again (English v0.95.9).")
        return data


def words(data):
    return struct.unpack(f"<{len(data) // 4}I", data[:len(data) // 4 * 4])


def functions(exe, module):
    """Direct call targets, from code only. The second list is the module's functions that the main program calls."""
    main = words(exe[0x800:])
    exe_end = EXE_BASE + 4 * len(main)
    found_main, found_module = {EXE_ENTRY, PATCH_CODE[0]}, set()

    def target(word):
        return 0x80000000 | (word & 0x3FFFFFF) << 2

    for i, word in enumerate(main):
        at = EXE_BASE + 4 * i
        in_patch = PATCH_CODE[0] <= at < PATCH_CODE[1]
        if not (EXE_CODE[0] <= at < EXE_CODE[1] or in_patch) or word >> 26 not in (2, 3):
            continue
        to, call = target(word), word >> 26 == 3
        if MODULE_BASE <= to < MODULE_BASE + len(module):
            found_module.add(to)
        elif PATCH_CODE[0] <= to < PATCH_CODE[1] or call and EXE_BASE <= to < exe_end:
            found_main.add(to)
        elif in_patch:
            found_main.add(to)  # where a patch jumps back into the middle of a function
    return sorted(found_main), sorted(found_module)


def main(args):
    if len(args) < 2 or args[0] not in ("check", "extract", "seeds") or (args[0] == "extract") != (len(args) == 3):
        print(__doc__)
        return 64
    disc = Disc(args[1])
    programs = {name: disc.program(name) for name in PROGRAMS}
    if args[0] == "check":
        print("Linda3 Again (English v0.95.9)")
    elif args[0] == "extract":
        out = Path(args[2])
        out.mkdir(parents=True, exist_ok=True)
        for name, data in programs.items():
            (out / name).write_bytes(data)
            print(out / name)
    else:
        found, _ = functions(programs[SERIAL], programs["SUBTITLE.DAT"])
        print("# Function addresses in SCPS_100.39, made by tools/linda3disc.py seeds. Addresses only, no game code.")
        print("\n".join(f"0x{a:08X}" for a in found))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except DiscError as error:
        print(error, file=sys.stderr)
        sys.exit(error.code)
