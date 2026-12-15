# MeSTalk

**MeshCore chat for the Atari ST family.** MeSTalk turns an Atari Mega STE into a node on a
[MeshCore](https://github.com/meshcore-dev/MeshCore) LoRa mesh. A small radio board plugs into the
serial port, and the Atari talks to it directly, in the style of the IRC client irssi: one full-screen
window per channel or chat, switched with the function keys.

- **No helper computer and no custom firmware.** The radio runs MeshCore's stock companion
  firmware; MeSTalk speaks its companion protocol itself.
- **Channels and direct chats:** Public, hashtag channels (`/join #name`) and private chats with
  contacts, with delivery marks (`[sent]`, `[delivered]`, `[failed]`).
- **The radio from the Atari:** node name, frequency, bandwidth, spreading factor, power, adverts and
  flood scope, all from the F1 control window.
- **20 windows:** F1 to F10, and Ctrl+F1 to F10 for 11 to 20. IRC-style commands
  (`/join`, `/part`, `/msg`, `/query`, `/names`, `/whois`, `/list`, `/win`, `/lastlog` ...).
- **The Atari's clock** is set from the radio's at start-up (`/tz` for your time zone).
- **Keyboard layouts:** US, UK, German, Italian, Swedish/Finnish, Norwegian and Danish.
- **44 KB**, runs from a floppy (or a Gotek floppy emulator) or a hard disk.

It works on a real Mega STE with a real radio: on 2026-12-14 its first messages over the air
were answered by 7 nodes on a test channel, 1 to 3 hops away.

| | |
|---|---|
| ![The F1 control window](docs/images/control.png) | ![A channel](docs/images/channel.png) |
| **F1, control:** the link, the radio, the node and its settings; commands and their answers | **A channel:** everyone's lines, yours marked `[sent]` |
| ![A direct chat](docs/images/direct.png) | ![The Help box](docs/images/help.png) |
| **A direct chat:** `[delivered]` once the other node confirms | **The Help key** shows every command |
| ![/list and /whois](docs/images/whois.png) | |
| **`/list` and `/whois`:** open windows, and one contact in detail | |

*Screenshots: Hatari (an Atari emulator) with the stand-in radio from `utils/sim/` on Modem 1, and
made-up names. On a real Mega STE with a real radio the Link line reads `Modem 2, 115200 baud`.*

## What you need

- An **Atari Mega STE** (tested). MeSTalk looks for the radio on **Modem 2** first. The stock
  firmware talks at a fixed 115200 baud, and only the SCC serial chip behind Modem 2 can run that fast.
  The TT and Falcon also have that chip but are untested. A plain ST or STE has only Modem 1, which
  stops at 19200; MeSTalk can use it, but the radio would need firmware rebuilt for 19200.
- **ST Medium or ST High** resolution (80 columns).
- A **MeshCore radio with a serial companion build** of the stock firmware. Tested: Seeed XIAO ESP32S3
  with the Wio-SX1262 board, MeshCore v1.17.1, build `Xiao_S3_WIO_companion_radio_serial`. A ready
  image is in [`dist/firmware/`](dist/firmware/).
- An **RS-232 level converter** board with a MAX3232 or SP3232 chip. The Atari's port uses about
  ±12 V; the radio's pins use 3.3 V and are destroyed by the Atari's levels.

## Wiring

![Wiring: radio TX, RX and GND through a level converter to the Atari's Modem 2](docs/images/wiring.svg)

| Radio | Converter, 3.3 V side | Converter, 9-pin side | Atari Modem 2 |
|---|---|---|---|
| TX | TX in | pin 3 | pin 2 (RX) |
| RX | RX out | pin 2 | pin 3 (TX) |
| GND | GND | pin 5 | pin 5 (GND) |
| 3V3 | VCC | | |

Three wires go to the Atari: TX, RX and GND. The converter needs power as well, so a fourth short
wire takes it from the radio's 3.3 V pin. Use 3.3 V, not 5 V, so that the converter's outputs stay
safe for the radio's pins. The radio itself is powered from USB. No handshake lines are used.
**If nothing comes through, swap TX and RX**: boards name these pins from different sides.

Details, and the pins on the tested board: [docs/connecting.md](docs/connecting.md).

## Install and start

1. Flash the radio once: see [dist/firmware/README.txt](dist/firmware/README.txt).
2. Put [`dist/MESTALK.ST`](dist/MESTALK.ST) on a floppy or a Gotek. It starts MeSTalk at boot from its
   AUTO folder; `MESTALK.PRG` is also in the disk's root, to start again from the desktop. Or copy
   [`dist/MESTALK.PRG`](dist/MESTALK.PRG) to any disk and double-click it.
3. F1's top line should read `Link: Modem 2, 115200 baud, connected`.
4. Set your keyboard once, for example `/keys de`. It is saved in `MESTALK.INF`.
5. `/advert flood` announces your node; `/join #name` joins a channel; F2 is Public.

The full list of keys and commands: [docs/user-guide.md](docs/user-guide.md), or the Help key.

## Building from source

On Debian 13 Linux:

```sh
toolchain/setup-linux.sh       # m68k gcc, Hatari and EmuTOS into ~/.local, no root needed
make                           # dist/MESTALK.PRG (needs vlink: see docs/building.md)
make floppy                    # dist/MESTALK.ST
make test                      # host unit tests, stand-in radio tests, 14 tests inside Hatari
```

[docs/building.md](docs/building.md) explains the toolchain, the tests and the emulator tools.

## Documentation

| Page | What |
|---|---|
| [docs/user-guide.md](docs/user-guide.md) | Windows, keys, every command, settings file |
| [docs/connecting.md](docs/connecting.md) | Radio, converter, wiring, flashing, first checks, troubleshooting |
| [docs/building.md](docs/building.md) | Toolchain, build, tests, floppy, screenshots, the stand-in radio |
| [docs/architecture.md](docs/architecture.md) | How the program is put together |
| [docs/firmware-behaviour.md](docs/firmware-behaviour.md) | What the stock MeshCore firmware does on its serial link, from its source |
| [CHANGELOG.md](CHANGELOG.md) | Releases |

## Contributing

Bug reports, layouts, radios that work and pull requests are welcome: see
[CONTRIBUTING.md](CONTRIBUTING.md) and the [code of conduct](CODE_OF_CONDUCT.md).

## Licence

MIT, see [LICENSE](LICENSE). The radio firmware images in `dist/firmware/` are MeshCore's, also MIT
(`dist/firmware/LICENSE-MeshCore.txt`). Other sources: [THIRD-PARTY.md](THIRD-PARTY.md).

The name: **Me**sh + **ST** + **talk**, with the S and T together, as classic ST software does.

## More projects

For more of my projects, from handmade keyboards to Home Assistant builds and 3D printing, see my blog
at [louie.se](https://louie.se). The story of how MeSTalk came about is there too:
[MeSTalk: an Atari Mega STE on the MeshCore mesh](https://louie.se/projects/mestalk-atari-mega-ste-on-the-meshcore-mesh/).
