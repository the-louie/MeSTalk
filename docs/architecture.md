# How MeSTalk is built

MeSTalk is one TOS program (`MESTALK.PRG`), written in C with a little 68000 assembler. It has no C
library and no GEM: it draws its own 80x25 character screen and talks to TOS only for the keyboard,
the clock, files and the serial ports. Most of the logic is in **pure modules** with no TOS calls.
These are compiled for the build machine too and tested there.

```
 keyboard ──> main.c ──> chat.c ──(commands)──> mcp.c encoders ──> serial.c ──> Modem 1 / Modem 2
               │           │                                                         │
               │           └──(events)<── mcp.c frame reader <── serial.c <──────────┘
               │           │
               └──> win.c (windows model) ──> con.c (screen)
```

## Modules

| Module | Pure? | Does |
|---|---|---|
| `main.c` | no | Start-up, the main loop: keys, the serial line, the clock, rendering. Finds the radio (`port.c`) and owns the settings |
| `chat.c`, `chat.h` | yes | The session with the radio: start-up handshake, channels, contacts, the message sync, incoming messages into windows, every `/command`, delivery marks, keep-alive, flood scopes |
| `mcp.c`, `mcp.h` | yes | MeshCore companion protocol: the frame reader (`>` + 16-bit length + frame), decoders for every answer and push, encoders for every command |
| `win.c`, `win.h` | yes | The irssi-style windows: a model (windows, lines, scrolling, input line, activity, the Help box) rendered into an 80x25 grid of characters and attributes |
| `con.c`, `con.h` | no | Puts the grid on screen: the system font from Line-A, drawn straight into screen memory, only the cells that changed |
| `keys.c`, `keytables.h` | yes | Keyboard layouts: scan code and shift state to a character |
| `chars.c` | yes | UTF-8 to and from the Atari character set |
| `settings.c` | partly | `MESTALK.INF`: parse and format are pure, load and save use GEMDOS |
| `sha256.c` | yes | SHA-256, for hashtag channel keys and flood-scope region keys |
| `port.c` | no | Finds the radio: asks on Modem 2 at 115200, then Modem 1 at 19200 |
| `serial.c`, `sccrx.S`, `mfprx.S` | no | The serial ports. Receive is interrupt-driven into a ring buffer: `sccrx.S` for the SCC (Modem 2), `mfprx.S` for the MFP (Modem 1) |
| `crt0.S`, `rt.c`, `rt.h`, `tos.h` | no | Program start, the few C library functions gcc needs, and the TOS calls as inline assembler |
| `le.h` | yes | Little-endian fields read and written byte by byte (the 68000 is big-endian and faults on odd addresses) |

## The session

`chat.c` runs the session as a small state machine, driven by frames from the radio and by the clock:

1. **Query:** `DEVICE_QUERY` asks for the radio's model and firmware, and says which protocol version
   MeSTalk speaks (3).
2. **Start:** `APP_START` gets the node's own info: name, key, radio settings.
3. **Channels:** `GET_CHANNEL` for each slot, until an empty one; each channel gets a window.
4. **Contacts:** `GET_CONTACTS` streams the contact list.
5. **Sync:** `SYNC_NEXT_MESSAGE` until `NO_MORE_MESSAGES`: messages that arrived while no app was
   connected.
6. **Ready:** new messages are announced by a `MSG_WAITING` push and fetched the same way. Adverts,
   path updates and delivery confirmations arrive as pushes.

Every command waits for its answer with a deadline; a lost answer is retried, and a radio that stops
answering is noticed by the keep-alive (`GET_DEVICE_TIME` after 15 s of quiet). Bytes that are not
part of a frame are counted: many of them mean the radio reset and printed its boot text, and the
session starts again.

## Testing

- The pure modules are `#include`d into host test programs (`atari-prg/tests/host/`) and run on the
  build machine. The chat session is tested by feeding it frames and checking the commands it
  sends and the windows it draws.
- The TOS-facing parts are tested inside Hatari (`atari-prg/tests/atari/`), with the stand-in radio
  on a FIFO pair wired to the emulated serial ports.
- The stand-in radio (`utils/sim/companionsim.py`) copies the stock firmware's behaviour from its
  source; [firmware-behaviour.md](firmware-behaviour.md) is the reference.
