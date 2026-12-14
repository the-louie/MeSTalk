# Connecting a MeshCore radio

MeSTalk talks to a MeshCore radio running the **stock companion firmware** over a serial line. This
page covers which radio to use, the wiring, flashing, and what to check the first time.

## How it fits together

```
MeshCore radio  --3.3 V serial-->  RS-232 level converter  --RS-232-->  Atari Modem 2
(stock firmware)                   (MAX3232 / SP3232)                   (MeSTalk)
```

- The radio speaks MeshCore's *companion protocol*, the same one the phone apps use over Bluetooth
  or USB. Here it goes over a UART (a plain serial port on two pins). MeSTalk is the app.
- The radio's pins work at 3.3 V. The Atari's serial ports are RS-232: about ±12 V, with the logic
  inverted. A **level converter** in between translates. Never wire the radio straight to the Atari:
  the RS-232 voltage destroys the radio's pins.
- **Speed:** stock firmware uses a fixed **115200 baud** (bits per second). On the Mega STE only
  **Modem 2** reaches that speed. Modem 2 is driven by the SCC chip (Zilog 85C30). Modem 1 is driven
  by the MFP chip (68901), which stops at 19200.

## The radio

Any MeshCore board with a **serial companion** build of the stock firmware works. A serial companion
build puts the companion link on a UART instead of Bluetooth or USB.

Tested: **Seeed XIAO ESP32S3 with the Wio-SX1262 LoRa board**, MeshCore **v1.17.1**, build environment
`Xiao_S3_WIO_companion_radio_serial`. Its UART is on pins D6 (TX, GPIO 43) and D7 (RX, GPIO 44).

Always fit the antenna before the radio is powered: sending without one can damage the radio.

### Flashing the tested board

A ready image is in [`dist/firmware/`](../dist/firmware/). It was built from upstream MeshCore
commit a366955c with `tools/build-radio-fw.sh`, and its SHA-256 sums are in the README there.

1. Install esptool (the ESP32 flashing tool): `pip install esptool`.
2. Hold the XIAO's **B** (boot) button, plug in the USB cable, and release the button.
3. Flash the whole image at offset 0:

   ```sh
   esptool --chip esp32s3 write_flash 0x0 meshcore-xiao-s3-wio-serial-merged.bin
   ```

   esptool finds the port itself; if it doesn't, add `--port COM5` (Windows) or
   `--port /dev/ttyACM0` (Linux).
4. Unplug the board and plug it in again.

To update only the program later and keep the node's settings and key, flash
`meshcore-xiao-s3-wio-serial-app.bin` at `0x10000` instead. A firmware update can leave the board
waiting: press its reset button once after flashing.

To build another board's serial firmware, look for an environment ending in
`_companion_radio_serial` in MeshCore's `variants/` folder. `tools/build-radio-fw.sh` shows the
steps (PlatformIO `pio run -e <env>`).

## The level converter

Use a small board with a **MAX3232** or **SP3232** chip; both work at 3.3 V. Most have a 9-pin
connector on one side and four pins on the other: VCC, GND, TXD and RXD.

- The tested board is a white one with screw terminals and an SP3232. A 4-pin HW-044 board echoed the
  Atari's own data back in an earlier project, so avoid that one.
- Power the converter from the radio's **3.3 V** pin. With 5 V its outputs would be 5 V, too much for
  the radio's pins.

## Wiring

![Wiring diagram](images/wiring.svg)

**Radio to converter** (4 short wires):

| Radio | Converter |
|---|---|
| TX (the radio sends) | TXD, the converter's logic **input** |
| RX (the radio receives) | RXD, the converter's logic **output** |
| GND | GND |
| 3V3 | VCC |

**Converter to Atari Modem 2** (3 wires; on the Mega STE, Modem 2 is the middle 9-pin male connector of
the three on the back):

| Converter 9-pin | Atari Modem 2 |
|---|---|
| 3 (its RS-232 out) | 2 (RX, the Atari receives) |
| 2 (its RS-232 in) | 3 (TX, the Atari sends) |
| 5 GND | 5 GND |

The Atari's port is wired like a PC's, so the line crosses: one side's TX goes to the other side's RX.
A null-modem cable does this, and so do three jumper wires. No handshake lines (RTS, CTS, DTR) are
used. The radio is powered from its own USB socket, from a phone charger or a computer.

**If nothing comes through, swap TX and RX** on either side. Boards label these pins from different
points of view, and the first try on the tested setup needed the swap.

## First start

1. Start MeSTalk in ST Medium or ST High.
2. It asks on Modem 2 at 115200, then on Modem 1 at 19200. F1's top line should then read
   `Link: Modem 2, 115200 baud, connected`, and the Radio, Node and Settings lines fill in.
3. Check:
   - **Connected:** the Radio line shows the radio's model and firmware version (for example
     `Xiao S3 WIO, firmware v1.17.1`).
   - **Settings:** `/radio 869.525 62.5 8 8` (frequency in MHz, bandwidth in kHz, spreading factor,
     coding rate) sets your region's settings and ends with "done.". Use the settings your local mesh
     uses.
   - **On the air:** `/advert flood` announces the node; within a few minutes "New contact: ..." lines
     appear in F1, and `/names` lists them.
   - **Messages:** a line typed in Public (F2) gets `[sent]`, and a phone on the same channel sees it.

## Troubleshooting

| What you see | What to do |
|---|---|
| "No answer yet; still asking on both ports.", or the Link line says "the radio does not answer" | Swap TX and RX. Check that GND is connected and the converter has power (3V3 to VCC). Check the radio has serial companion firmware. |
| Connected, then "Lost the radio: it stopped answering" | The radio was unplugged or reset. MeSTalk looks for it again by itself; `/reconnect` asks at once. |
| "The radio restarted; starting again." | The radio reset (its boot text came down the line). Normal after a power cut; if it repeats, check the radio's power supply. |
| Garbled or missing letters | Bytes are being lost. Check the wiring and the converter; keep the cable short. |
| Wrong characters when typing | Set your keyboard with `/keys` (us, uk, de, it, se, no, dk). |
| Link says Modem 1 | The radio answered on Modem 1 at 19200, which means modified firmware. `/port 2` asks on Modem 2. |
