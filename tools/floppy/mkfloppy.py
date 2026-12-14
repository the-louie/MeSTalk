#!/usr/bin/env python3
"""Build a 720 KB Atari floppy image (.ST) that starts MeSTalk at boot.

    tools/floppy/mkfloppy.py dist/MESTALK.PRG dist/MESTALK.ST

The image holds AUTO\\MESTALK.PRG (TOS runs it at boot) and MESTALK.PRG in
the root (to start it again from the desktop after /quit). It is a plain
FAT12 disk with the Atari boot sector layout, the format TOS writes itself:
80 tracks, 2 sides, 9 sectors of 512 bytes, 2 sectors a cluster, 112 root
entries, media byte 0xF9. The boot sector is not executable (its checksum
is kept away from 0x1234). No external tools needed.
"""
import struct
import sys
from pathlib import Path

SECTOR, TRACKS, SIDES, SPT = 512, 80, 2, 9
TOTAL = TRACKS * SIDES * SPT              # 1440 sectors
SPC, RESERVED, FATS, FAT_SECTORS, ROOT_ENTRIES = 2, 1, 2, 3, 112
ROOT_SECTORS = ROOT_ENTRIES * 32 // SECTOR
DATA = RESERVED + FATS * FAT_SECTORS + ROOT_SECTORS
CLUSTER = SPC * SECTOR
CLUSTERS = (TOTAL - DATA) // SPC

# FAT date/time of every entry: 2026-12-14 12:00
DATE = ((2026 - 1980) << 9) | (12 << 5) | 14
TIME = 12 << 11


def boot_sector(label_serial: int) -> bytes:
    b = bytearray(SECTOR)
    b[0:2] = b"\x60\x38"                               # BRA.S, as TOS writes
    b[2:8] = b"MeSTlk"                                 # OEM / loader name
    b[8:11] = label_serial.to_bytes(3, "little")
    struct.pack_into("<HBHBHHBHHH", b, 11, SECTOR, SPC, RESERVED, FATS, ROOT_ENTRIES,
                     TOTAL, 0xF9, FAT_SECTORS, SPT, SIDES)
    words = sum(struct.unpack(">256H", b)) & 0xFFFF
    if words == 0x1234:                                # would be "executable": nudge it
        b[0x1FE] ^= 1
    return bytes(b)


def entry(name: str, ext: str, attr: int, cluster: int, size: int) -> bytes:
    return struct.pack("<8s3sB10sHHHI", name.encode().ljust(8), ext.encode().ljust(3), attr,
                       bytes(10), TIME, DATE, cluster, size)


class Disk:
    def __init__(self):
        self.img = bytearray(TOTAL * SECTOR)
        self.fat = [0xFF9, 0xFFF] + [0] * CLUSTERS
        self.next = 2

    def alloc(self, data: bytes) -> int:
        """Store data in a chain of free clusters; returns the first (0 if empty)."""
        n = max(1, -(-len(data) // CLUSTER))
        first = self.next
        if first + n > CLUSTERS + 2:
            sys.exit("mkfloppy: the files do not fit on 720 KB")
        for i in range(n):
            c = first + i
            self.fat[c] = c + 1 if i < n - 1 else 0xFFF
            off = (DATA + (c - 2) * SPC) * SECTOR
            part = data[i * CLUSTER:(i + 1) * CLUSTER]
            self.img[off:off + len(part)] = part
        self.next += n
        return first

    def fat_bytes(self) -> bytes:
        out = bytearray(FAT_SECTORS * SECTOR)
        for i in range(0, len(self.fat) - 1, 2):
            a, b = self.fat[i], self.fat[i + 1]
            j = i * 3 // 2
            out[j:j + 3] = bytes([a & 0xFF, ((a >> 8) & 0x0F) | ((b & 0x0F) << 4), b >> 4])
        return bytes(out)


def build(prg: bytes, label: str = "MESTALK") -> bytes:
    d = Disk()
    auto = d.alloc(bytes(CLUSTER))                     # the AUTO folder, filled in below
    in_auto = d.alloc(prg)
    in_root = d.alloc(prg)
    auto_dir = (entry(".", "", 0x10, auto, 0) + entry("..", "", 0x10, 0, 0)
                + entry("MESTALK", "PRG", 0x20, in_auto, len(prg)))
    off = (DATA + (auto - 2) * SPC) * SECTOR
    d.img[off:off + len(auto_dir)] = auto_dir
    root = (entry(label[:8], label[8:11], 0x08, 0, 0)
            + entry("AUTO", "", 0x10, auto, 0)
            + entry("MESTALK", "PRG", 0x20, in_root, len(prg)))
    d.img[0:SECTOR] = boot_sector(0x4D5354)
    fat = d.fat_bytes()
    for k in range(FATS):
        off = (RESERVED + k * FAT_SECTORS) * SECTOR
        d.img[off:off + len(fat)] = fat
    off = (RESERVED + FATS * FAT_SECTORS) * SECTOR
    d.img[off:off + len(root)] = root
    return bytes(d.img)


def main(argv):
    if len(argv) != 3:
        sys.exit(__doc__)
    Path(argv[2]).write_bytes(build(Path(argv[1]).read_bytes()))
    print(f"{argv[2]}: 720 KB, AUTO\\MESTALK.PRG and MESTALK.PRG")


if __name__ == "__main__":
    main(sys.argv)
