# Building and testing

MeSTalk is C and a little 68000 assembler, built on Linux with a cross compiler. There is no C
library: the program is built freestanding and calls TOS (the Atari's operating system) directly.

## Toolchain

| Tool | Why |
|---|---|
| `m68k-linux-gnu-gcc` (gcc 14) | Compiles for the 68000. Only its code generation is used, never its Linux libc |
| `vlink` | Links the ELF objects into a TOS program (`-b ataritos`) |
| Hatari 2.5 and EmuTOS 1.4 | The emulator and a free TOS, for the tests that run on an emulated Mega STE |
| Python 3 | The stand-in radio, the floppy builder and the test helpers |
| A host C compiler (`cc`) | The host unit tests |

`toolchain/setup-linux.sh` installs them into `~/.local` on Debian 13 (trixie), without root: it
fetches the Debian packages with `apt-get download` and unpacks them, and downloads EmuTOS. Put
`~/.local/bin` on your `PATH`. It also installs PlatformIO, which is only needed to rebuild the radio
firmware.

With root, on another distribution: install `gcc-m68k-linux-gnu`, Hatari 2.5 or newer and Python 3,
and put EmuTOS's `etos256us.img` in `~/.local/share/hatari/` (or set `EMUTOS=/path/to/etos256us.img`).
The tests were run with Hatari 2.5.0.

### vlink

vlink, by Frank Wille, links the compiled objects into a TOS program. Since November 2026 its source
is no longer offered for download: its author sends it by e-mail on request (see
<http://sun.hasenbraten.de/vlink/>). Once you have the tarball:

```sh
VLINK_TGZ=/path/to/vlink.tar.gz toolchain/setup-linux.sh
```

or build it by hand (`make CC=cc` in its folder; serially, its Makefile races under `-j`) and put
`vlink` on your `PATH`. Without vlink you can still run `make host-test` and `make py-test`, and the
ready-built `dist/MESTALK.PRG` and `dist/MESTALK.ST` are in the repository.

## Build

```sh
make            # dist/MESTALK.PRG
make floppy     # dist/MESTALK.ST: 720 KB, AUTO\MESTALK.PRG and MESTALK.PRG
make clean
```

`tools/check-68000.sh` runs on every object: it disassembles the code and fails the build on any
instruction the 68000 does not have. The compiler flags keep gcc 14 from emitting word or long
accesses at odd addresses, which are a bus error on a 68000. The few libgcc helpers that pass the check are
linked from `build/libgcc68000.a`; `rt.c` has the rest.

The floppy image is written by `tools/floppy/mkfloppy.py` (plain FAT12 in the layout TOS writes
itself). It needs no other tools.

## Tests

```sh
make test       # everything: build, host tests, Python tests, Hatari tests
make host-test  # host unit tests only (no cross compiler needed)
make py-test    # the stand-in radio's tests only
```

| Kind | Where | What |
|---|---|---|
| Host unit tests | `atari-prg/tests/host/test_*.c` | The pure modules (protocol, chat session, windows, settings, keyboard, SHA-256, characters) compiled for the build machine. Each test `#include`s the `.c` files it tests |
| Stand-in tests | `utils/sim/test_companionsim.py` | That the stand-in radio behaves as the firmware does |
| Hatari tests | `atari-prg/tests/atari/t_*.c` | 14 programs run on an emulated Mega STE under EmuTOS. Each writes `C:\RESULT.TXT` ending in `PASS` |

How a Hatari test runs (`tools/run-atari-test.sh`):

- `tools/hatari-run.sh` copies the test program to a fresh drive C:, starts Hatari headless in
  fast-forward, and collects what the program wrote.
- Files next to the test give it a radio and checks: `<name>.setup` starts the stand-in radio on a FIFO
  pair wired to Modem 1 or Modem 2; `<name>.check` checks what was sent; `<name>.teardown` stops
  helpers; `<name>.res` lists the resolutions to run in; `<name>.opts` passes extra options.
- Tests that draw the screen dump it (`dump.h`); `tools/scr2png.py SCREEN.BIN out.png` turns a dump
  into a picture.

**Known emulator limit:** Hatari 2.5 receives nothing usable on Modem 2 at 115200, so the Modem 2
tests run at 57600 (`port_fast`). 115200 itself has been proven only on a real Mega STE. In real time
(not fast-forward), Hatari's Modem 2 also loses bytes when the radio sends back to back; the screenshot
tool uses Modem 1 at 19200 for that reason.

## The stand-in radio

`utils/sim/companionsim.py` is a MeshCore companion radio in Python, written from the firmware's source
([firmware-behaviour.md](firmware-behaviour.md) lists every behaviour it copies, C-01 to C-49, with
`file:line` references). It answers the commands MeSTalk uses, and also copies the firmware's quirks:
the boot text at every reset, the queue of messages that arrived while no app was connected, the
contact sync, stalls while it writes flash, and replies paced at the line rate. It can make up a mesh:
contacts, channel chatter, packets heard, and lost acknowledgements.

```sh
utils/sim/companionsim.py --pty                                  # a pseudo-terminal
utils/sim/companionsim.py --serial /dev/ttyUSB0 --baud 19200     # a real serial port
utils/sim/companionsim.py --fifo-in IN --fifo-out OUT            # for Hatari
utils/sim/companionsim.py --help                                 # contacts, chatter, loss, reboots ...
```

Wired to a real Atari through a USB-serial adapter and a null-modem cable, it lets MeSTalk be tried
without a radio.

## Watching it in the emulator

- `tools/live/run.sh [low|med|high]` runs MeSTalk in Hatari with the stand-in radio on Modem 1, inside a Docker
  container with a VNC and browser (noVNC) view on ports 5900 and 6080. `FLOPPY=1` boots
  `dist/MESTALK.ST` instead. The VNC password is made on the first run and kept in
  `~/.config/meshchat-live/`.
- `tools/screenshots/take.py [dir]` takes the README's screenshots (default `docs/images/`): it starts
  Hatari and the stand-in, types commands through Hatari's command FIFO, and saves PNGs. It runs in
  real time, about 90 seconds.

## Keyboard tables

`atari-prg/src/keytables.h` is generated: `tools/keys/mkkeys.py <folder> > atari-prg/src/keytables.h`,
where the folder holds EmuTOS's `bios/keyb_*.h` files. The Danish table is derived from the Norwegian
one in the script. See [THIRD-PARTY.md](../THIRD-PARTY.md).

## Radio firmware

`tools/build-radio-fw.sh <MeshCore checkout> [commit] [out dir]` builds the stock serial companion
firmware for the XIAO ESP32S3 + Wio-SX1262 with PlatformIO, and writes the images, their SHA-256 sums
and flashing instructions. The images in `dist/firmware/` were built this way from commit a366955c
(MeshCore v1.17.1).
