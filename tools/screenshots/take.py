#!/usr/bin/env python3
"""Take the README's screenshots: MeSTalk in Hatari (Mega STE, EmuTOS, ST
Medium) talking to the stand-in radio on Modem 1 at 19200, driven by key presses
sent through Hatari's command FIFO.

    tools/screenshots/take.py [OUTDIR]        default docs/images

Needs what `make test` needs (hatari, EmuTOS at $EMUTOS or
~/.local/share/hatari/etos256us.img) and a built dist/MESTALK.PRG. Runs in
real time, about 90 seconds. Every name on the screen comes from the
stand-in (utils/sim/companionsim.py), not from a real mesh.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOS = Path(os.environ.get("EMUTOS", Path.home() / ".local/share/hatari/etos256us.img"))

# US layout scan codes (MESTALK.INF selects keys=us for the run)
ROWS = {"1234567890-=": 0x02, "qwertyuiop[]": 0x10, "asdfghjkl;'": 0x1E, "zxcvbnm,./": 0x2C}
SHIFTED = {"!": "1", "@": "2", "#": "3", "$": "4", "%": "5", "^": "6", "&": "7", "*": "8",
           "(": "9", ")": "0", "_": "-", "+": "=", ":": ";", '"': "'", "<": ",", ">": ".", "?": "/"}
SPACE, RETURN, SHIFT, ALT, HELP = 0x39, 0x1C, 0x2A, 0x38, 0x62
F = {n: 0x3A + n for n in range(1, 11)}        # F1 = 0x3B


def scan(ch):
    shift = ch.isupper() or ch in SHIFTED
    base = SHIFTED.get(ch, ch.lower())
    if base == " ":
        return SPACE, False
    for row, first in ROWS.items():
        if base in row:
            return first + row.index(base), shift
    raise ValueError(f"no key for {ch!r}")


class Hatari:
    def __init__(self, fifo):
        self.fifo = fifo

    def cmd(self, text):
        with open(self.fifo, "w") as f:
            f.write(text + "\n")
        time.sleep(0.06)

    def key(self, code, shift=False):
        # keydown/keyup in order, a few frames apart: keypress is queued
        # differently and lets Shift land on the wrong key
        if shift:
            self.cmd(f"hatari-event keydown {SHIFT}")
        self.cmd(f"hatari-event keydown {code}")
        self.cmd(f"hatari-event keyup {code}")
        if shift:
            self.cmd(f"hatari-event keyup {SHIFT}")

    def type(self, text, enter=True):
        for ch in text:
            self.key(*scan(ch))
        if enter:
            self.key(RETURN)

    def shot(self):
        self.cmd("hatari-shortcut screenshot")
        time.sleep(1.0)


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "docs/images").resolve()
    prg = ROOT / "dist/MESTALK.PRG"
    if not prg.exists():
        sys.exit("build dist/MESTALK.PRG first (make)")
    if not TOS.exists():
        sys.exit(f"no EmuTOS image at {TOS}")
    work = Path(tempfile.mkdtemp(prefix="mestalk-shots-"))
    try:
        c, shots, home = work / "c", work / "shots", work / "home"
        for d in (c, shots, home):
            d.mkdir()
        shutil.copy(prg, c / "MESTALK.PRG")
        (c / "MESTALK.INF").write_bytes(b"keys=us\r\n")
        sim = subprocess.Popen([sys.executable, str(ROOT / "utils/sim/companionsim.py"),
                                "--fifo-in", str(work / "scc-in"), "--fifo-out", str(work / "scc-out"),
                                "--name", "Mega STE", "--chatter", "10", "--busy", "0", "--loss", "0",
                                # Modem 1 at 19200: Hatari's Modem 2 (SCC) loses bytes at
                                # 115200 in real time, the real Mega STE does not
                                "--booted", "--baud", "19200",
                                "--duration", "200"],
                               stdout=open(os.environ.get("SIMLOG", os.devnull), "w"), stderr=subprocess.STDOUT)
        for _ in range(50):
            if (work / "scc-in").exists() and (work / "scc-out").exists():
                break
            time.sleep(0.1)
        fifo = work / "cmd"
        env = dict(os.environ, HOME=str(home), SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        emu = subprocess.Popen(["hatari", "--machine", "megaste", "--memsize", "4", "--tos", str(TOS),
                                "--monitor", "rgb", "--tos-res", "med", "--zoom", "1",
                                "--harddrive", str(c), "--auto", "C:\\MESTALK.PRG",
                                "--sound", "off", "--confirm-quit", "false", "--statusbar", "false",
                                "--drive-led", "false", "--crop", "true",
                                "--rs232-in", str(work / "scc-in"), "--rs232-out", str(work / "scc-out"),
                                "--cmd-fifo", str(fifo), "--screenshot-dir", str(shots),
                                "--screenshot-format", "png"],
                               env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            for _ in range(100):
                if fifo.exists():
                    break
                time.sleep(0.1)
            h = Hatari(fifo)
            time.sleep(25)                       # EmuTOS boots, MeSTalk finds the radio
            names = []

            h.type("/scope se-jkp")
            time.sleep(2)
            h.type("/names")
            time.sleep(2)
            h.shot(); names.append("control")

            h.key(F[2])                          # Public: the stand-in's chatter
            time.sleep(12)
            h.type("Hello from a Mega STE")
            time.sleep(6)
            h.shot(); names.append("channel")

            h.type("/msg Anna hi Anna, the Atari is on the mesh")
            time.sleep(8)
            h.shot(); names.append("direct")

            h.key(F[1])
            h.type("/list")
            time.sleep(2)
            h.key(HELP)
            time.sleep(2)
            h.shot(); names.append("help")
            h.key(HELP)

            h.type("/whois Anna")
            time.sleep(2)
            h.shot(); names.append("whois")
        finally:
            emu.terminate()
            sim.terminate()
            emu.wait(10)
        got = sorted(shots.glob("*.png"))
        if len(got) != len(names):
            sys.exit(f"expected {len(names)} screenshots, got {len(got)}")
        out.mkdir(parents=True, exist_ok=True)
        for src, name in zip(got, names):
            shutil.copy(src, out / f"{name}.png")
            print(out / f"{name}.png")
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
