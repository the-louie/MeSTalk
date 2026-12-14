# MeshCore companion radio: what the stock firmware does on its serial link

This page describes, from the source code, everything the stock MeshCore companion
firmware sends and accepts on its serial companion link. It is written so that the
Python stand-in radio can copy it closely enough that the real radio holds no surprises.

## Source and how to read the references

- Repository: MeshCore (MIT licence, https://github.com/meshcore-dev/MeshCore), commit
  **a366955c** ("Merge pull request #3528", 2026-09-30, tag companion-v1.17.1 plus 6 commits).
  Every reference below is `file:line` at that commit, read with `git show a366955c:<path>`.
- The serial build uses `MultiSerialInterface` (added upstream by commit e672679d, "refactored
  companion interfaces to allow for multiple active connection modes"), so this page covers it.
- Short names used below:

| Short name | Path at a366955c |
|---|---|
| `MyMesh.cpp`, `MyMesh.h` | `examples/companion_radio/MyMesh.{cpp,h}` |
| `main.cpp` | `examples/companion_radio/main.cpp` |
| `DataStore.cpp` | `examples/companion_radio/DataStore.cpp` |
| `NodePrefs.h` | `examples/companion_radio/NodePrefs.h` |
| `UITask.cpp` | `examples/companion_radio/ui-new/UITask.cpp` |
| `ASI.cpp`, `ASI.h` | `src/helpers/ArduinoSerialInterface.{cpp,h}` |
| `BSI.h` | `src/helpers/BaseSerialInterface.h` |
| `MSI.h` | `src/helpers/MultiSerialInterface.h` |
| `BCM.cpp`, `BCM.h` | `src/helpers/BaseChatMesh.{cpp,h}` |
| `Mesh.cpp`, `Dispatcher.cpp`, `MeshCore.h`, `Packet.h` | `src/…` |
| `ESP32Board.h` | `src/helpers/ESP32Board.h` |
| `variant.ini` | `variants/xiao_s3_wio/platformio.ini` |
| `pio.ini` | `platformio.ini` (repository root) |

- Facts that come from outside the MeshCore repository (the ESP32 Arduino core, the
  ESP32-S3 chip) are marked **[outside source]** and name where they come from. Facts
  that still need checking on the real radio are marked **[check on hardware]**.
- All multi-byte numbers in frames are **little-endian** (low byte first): the firmware
  `memcpy`s native ESP32 integers into the frame (e.g. `MyMesh.cpp:1204`, `:1238`).

## Build settings for this radio

Build `Xiao_S3_WIO_companion_radio_serial` (`variant.ini:177-198`):

| Setting | Value | Source |
|---|---|---|
| Companion UART | `HardwareSerial(1)`, TX pin **D6**, RX pin **D7** | `variant.ini:185-186`, `main.cpp:64`, `:227` |
| Baud | **115200**, 8N1 (Arduino default config) | `main.cpp:228` |
| `MAX_CONTACTS` | **350** | `variant.ini:182` |
| `MAX_GROUP_CHANNELS` | **40** | `variant.ini:183` |
| `OFFLINE_QUEUE_SIZE` | **16** (not set in this build, so the default applies; the USB, BLE and WiFi builds set 256) | `MyMesh.h:62-64`, compare `variant.ini:138` |
| Display | `SSD1306Display` (OLED, optional) | `variant.ini:184` |
| Default radio | 869.618 MHz, 62.5 kHz bandwidth, SF8, CR 5, 22 dBm | `pio.ini:29-31`, `MyMesh.h:48-49`, `variant.ini:30` |
| Private key export/import | **enabled** | `pio.ini:33-34` |
| `MESH_DEBUG`, `MESH_PACKET_LOGGING` | **off** (commented out) | `variant.ini:187-188` |
| GPS | off (`-UENV_INCLUDE_GPS` after the sensor flags) | `variant.ini:9` |
| Firmware version reported | `FIRMWARE_VER_CODE` 13, `"v1.17.1"`, build date `"14 Aug 2026"` unless `build.sh` overrides them | `MyMesh.h:8-16`, `build.sh:133-150` |

[outside source: ESP32 Arduino core 2.0.17, `variants/XIAO_ESP32S3/pins_arduino.h:13-14,40-41`]
D6 is GPIO 43 and D7 is GPIO 44. These are also the chip's default **UART0** pins
(`TX = 43`, `RX = 44`). See "Boot text on the link" below.

## 1. Link framing

### Frame format

| Direction | Bytes | Source |
|---|---|---|
| Client to radio | `'<'` (0x3C), length low byte, length high byte, then *length* payload bytes | `ASI.cpp:45-58` |
| Radio to client | `'>'` (0x3E), length low byte, length high byte, then *length* payload bytes | `ASI.cpp:30-36` |

- The payload's first byte is the command code (client to radio) or the reply/push code
  (radio to client).
- There is **no checksum, no escaping and no end marker** in either direction.
- `MAX_FRAME_SIZE` is **176** payload bytes (`BSI.h:5`).

### What the radio does with what it receives (`ASI.cpp:39-73`)

- **Idle:** every byte other than `'<'` is thrown away (`ASI.cpp:45-49`). Garbage between
  frames is therefore harmless, unless it contains `'<'`.
- After `'<'`, the next two bytes are always taken as the length, whatever they are
  (`ASI.cpp:50-57`). A stray `'<'` in garbage therefore starts a "frame" whose length is
  made of the two bytes after it.
- **Length 0:** goes back to idle, and nothing is processed (`ASI.cpp:57`).
- **Oversize (length > 176):** the radio reads all *length* bytes, keeps the first 176 and
  **processes the frame as a 176-byte command** (`ASI.cpp:60-66`). It is not rejected.
- **Partial frame:** there is **no inter-byte timeout**. The state machine waits for the
  rest of the frame for ever, and the next command's bytes are taken as its continuation
  (`ASI.cpp:59-69`; `enable()` at `ASI.cpp:8-11` is the only reset, and it is called only at
  start-up, `MyMesh.cpp:1017-1020`). One lost byte therefore swallows the start of the next
  frame. A corrupted length byte can make the radio swallow up to 65535 bytes.
- Only **one frame is handled per main-loop pass**: `checkRecvFrame()` returns as soon as
  one frame is complete, and the rest stays in the UART buffer (`ASI.cpp:64-68`,
  `MyMesh.cpp:2202-2205`).
- The receive buffer is `cmd_frame[MAX_FRAME_SIZE + 1]`, and it is **not cleared between
  commands** (`MyMesh.h:235`). Commands that do not check their length read stale bytes
  from earlier commands (see section 7).

### What the radio does when it sends

- `writeFrame()` refuses any frame longer than 176 bytes: it **sends nothing** and returns
  0 (`ASI.cpp:25-28`). No caller retries.
- The 3 header bytes and the payload are written back to back from the single main loop
  (`ASI.cpp:35-36`). A push is never written in the middle of another frame.
- `isWriteBusy()` is always false (`ASI.cpp:20-22`), so the radio never paces itself.
- [outside source: ESP32 Arduino core 2.0.17, `cores/esp32/HardwareSerial.cpp:72-73`]
  `HardwareSerial` has a 256-byte receive ring buffer and **no transmit buffer**: `write()`
  blocks until the bytes fit in the 128-byte hardware FIFO (first in, first out). The
  firmware never calls `setRxBufferSize()`. There is **no hardware flow control** (RTS/CTS
  are not set, `main.cpp:227-228`).

### `isConnected()`: what gates the pushes

- `ArduinoSerialInterface::isConnected()` **always returns true**, "no way of knowing, so
  assume yes" (`ASI.cpp:16-18`).
- `MultiSerialInterface::isConnected()` is true when it is enabled and any interface says
  it is connected (`MSI.h:117-132`). It is enabled at `main.cpp:233` through
  `MyMesh::startInterface()` (`MyMesh.cpp:1017-1020`, `MSI.h:94-101`).
- So, from the end of `setup()`, every push that checks `isConnected()` **is always sent**,
  whether or not any client is attached, has sent `DEVICE_QUERY`, or has sent `APP_START`.
  There is no "connected" state on a wired serial link.
- The only time it is false is after `CMD_FACTORY_RESET`, which disables the interface
  (`MyMesh.cpp:1917-1920`).

### Boot text on the link

- `Serial.begin(115200)` at `main.cpp:117` is the USB port, not D6/D7: the board sets
  `ARDUINO_USB_CDC_ON_BOOT=1` [outside source: `boards/seeed_xiao_esp32s3.json`, PlatformIO
  espressif32 6.11.0]. `MESH_DEBUG` output and the CLI rescue text (`MyMesh.cpp:2024-2199`)
  go to USB, not to the companion link.
- [outside source: ESP32 Arduino core 2.0.17, `tools/sdk/esp32s3/qio_opi/include/sdkconfig.h`:
  `CONFIG_ESP_CONSOLE_UART_NUM 0`, `CONFIG_ESP_CONSOLE_UART_BAUDRATE 115200`,
  `CONFIG_BOOTLOADER_LOG_LEVEL 0`, `CONFIG_LOG_DEFAULT_LEVEL 1`] The system console is
  UART0 at 115200 on GPIO 43, **the same pin as D6**. The second-stage bootloader is silent,
  but the ESP32-S3 **ROM prints a boot banner** of a few hundred bytes of ASCII text
  ("ESP-ROM:esp32s3-…", "rst:…", "load:…", "entry …") on UART0 at every reset. ESP-IDF
  error-level log lines ("E (…) …") can also appear until `main.cpp:227` moves GPIO 43 to
  UART1. **[check on hardware]**: the exact text, and whether anything appears after
  `main.cpp:227`.
- So the client must expect **ASCII junk on its receive line at every radio reset**
  (power-on, `CMD_REBOOT`, `CMD_FACTORY_RESET`, crash, brownout), and must resync by
  looking for `'>'` followed by a sane length.
- Bytes the client sends before `main.cpp:228` are lost. The firmware answers nothing until
  `setup()` reaches `main.cpp:233`. Before that it initialises the radio, mounts SPIFFS
  (the ESP32 flash file system), formatting it if mounting fails (`SPIFFS.begin(true)`,
  `main.cpp:174`), and loads identity, prefs, contacts and channels (`MyMesh.cpp:901-983`).
  The duration is not in the source: **[check on hardware]**.
- If the user long-presses the button within 8 s of start-up, the firmware enters **CLI
  rescue mode** (`UITask.cpp:897-903`). Then `MyMesh::loop()` stops calling
  `checkSerialInterface()` (`MyMesh.cpp:2232-2236`): the companion link goes **silent
  until reboot**. The rescue CLI listens on USB only (`MyMesh.cpp:2030-2039`).

## 2. Commands the radio accepts

Notation: `u8`, `i8`, `u16`, `u32`, `i32` are little-endian integers; `[n]` is n raw bytes;
`text…` is the rest of the frame, with no terminating zero. "OK" is the 1-byte frame `00`.
"ERR n" is the 2-byte frame `01 n`.

Error codes (`MyMesh.cpp:130-135`): 1 `UNSUPPORTED_CMD`, 2 `NOT_FOUND`, 3 `TABLE_FULL`,
4 `BAD_STATE`, 5 `FILE_IO_ERROR`, 6 `ILLEGAL_ARG`. `RESP_CODE_DISABLED` (15) is the 1-byte
frame `0F` (`MyMesh.cpp:160-164`).

**Dispatch rule:** `handleCmdFrame()` is one `if … else if` chain on the first byte
**and** a minimum length (`MyMesh.cpp:1022-2013`). A known command that is **too short**
falls through to the final `else`, and the radio answers **ERR 1** (`UNSUPPORTED_CMD`),
not ERR 6 (`MyMesh.cpp:2010-2012`). Unknown codes (0, 44-49, 53, 66-255) also give ERR 1.

Common reply `RESP_CODE_SENT` (6), 10 bytes: `06`, `u8 flood` (1 = sent as flood, 0 =
direct), `u32 tag_or_ack`, `u32 est_timeout_ms` (e.g. `MyMesh.cpp:1120-1124`).

Flash writes: "prefs" = `savePrefs()` rewrites `/prefs.json` (`MyMesh.h:168-172`,
`DataStore.cpp:249-250`). "lazy contacts" = the whole `/contacts3` file (152 bytes per
contact, `DataStore.cpp:290-313`) is rewritten **5 s later** from the main loop
(`MyMesh.cpp:107`, `:2238-2242`), which blocks the loop for the write. "channels" =
`/channels2`, all 40 slots × 68 bytes (`DataStore.cpp:348-366`).

| Code | Name | Request after the code byte | Replies | Flash / slow |
|---|---|---|---|---|
| 1 | `APP_START` | `[7]` reserved, then optional app name text; needs len ≥ 8 | `SELF_INFO` (5), section 6. Also stops a running contact sync (`MyMesh.cpp:1050`) | no |
| 2 | `SEND_TXT_MSG` | `u8 txt_type`, `u8 attempt`, `u32 timestamp`, `[6]` pubkey prefix, `text…`; len ≥ 14 | `SENT` (6) with expected ACK (0 for CLI data); ERR 2 if no such contact; ERR 1 if txt_type is not 0 (plain) or 1 (CLI data); ERR 3 if the text is over 160 bytes (`BCM.cpp:422`) or no packet is free (`MyMesh.cpp:1085-1130`). For txt_type 1 the radio replaces the timestamp with its own clock (`MyMesh.cpp:1103`) | no |
| 3 | `SEND_CHANNEL_TXT_MSG` | `u8 txt_type` (must be 0), `u8 channel_idx`, `u32 timestamp`, `text…` | OK; ERR 1 if txt_type ≠ 0; ERR 2 if idx ≥ 40 **or** no packet free (`MyMesh.cpp:1131-1150`). Sent text is `"<node name>: <text>"`, silently cut to 160 bytes (`BCM.cpp:487-498`) | no |
| 4 | `GET_CONTACTS` | optional `u32 since` (len ≥ 5) | section 5; ERR 4 if a sync is already running | no |
| 5 | `GET_DEVICE_TIME` | – | `CURR_TIME` (9): `09 u32 epoch_secs` (`MyMesh.cpp:1234-1239`) | no |
| 6 | `SET_DEVICE_TIME` | `u32 epoch_secs`; len ≥ 5 | OK if the new time is **≥ the current time**, else **ERR 6**: the clock can only move forward (`MyMesh.cpp:1240-1249`) | no |
| 7 | `SEND_SELF_ADVERT` | optional `u8` 1 = flood, else zero-hop | OK; ERR 3 if no packet (`MyMesh.cpp:1250-1269`) | no |
| 8 | `SET_ADVERT_NAME` | `name…` (cut to 31 bytes); len ≥ 2 | OK (`MyMesh.cpp:1212-1218`) | prefs |
| 9 | `ADD_UPDATE_CONTACT` | contact layout of section 5 without `lastmod`, optional `i32 lat, i32 lon`, optional `u32 lastmod`; len ≥ 36 (but reads 99 bytes whatever the length) | OK; ERR 3 if full (`MyMesh.cpp:1281-1301`, `:189-212`) | lazy contacts |
| 10 | `SYNC_NEXT_MESSAGE` | – | next queued message (7, 8, 16, 17 or 27) or `NO_MORE_MESSAGES` (`0A`), section 4 | no |
| 11 | `SET_RADIO_PARAMS` | `u32 freq_khz`, `u32 bw_hz`, `u8 sf`, `u8 cr`, optional `u8 repeat` | OK; ERR 6 if out of range (freq 150000-2500000, bw 7000-500000, sf 5-12, cr 5-8) or repeat on a frequency not allowed (`MyMesh.cpp:1379-1414`). **No length check**: a short frame uses stale bytes | prefs; re-tunes the radio |
| 12 | `SET_RADIO_TX_POWER` | `i8 dbm` | OK; ERR 6 outside -9…22 (`MyMesh.cpp:1415-1424`) | prefs |
| 13 | `RESET_PATH` | `[32]` pubkey; len ≥ 33 | OK; ERR 2 (`MyMesh.cpp:1270-1280`) | lazy contacts |
| 14 | `SET_ADVERT_LATLON` | `i32 lat×1e6`, `i32 lon×1e6`, optional `i32 alt`; len ≥ 9 | OK; ERR 6 if out of range (`MyMesh.cpp:1219-1233`) | prefs |
| 15 | `REMOVE_CONTACT` | `[32]` pubkey (no length check) | OK; ERR 2 (`MyMesh.cpp:1302-1311`) | deletes the advert file at once, then lazy contacts |
| 16 | `SHARE_CONTACT` | `[32]` pubkey (no length check) | OK; ERR 3 if no stored advert or no packet; ERR 2 (`MyMesh.cpp:1312-1323`) | reads flash |
| 17 | `EXPORT_CONTACT` | none = self, or `[32]` pubkey | `EXPORT_CONTACT` (11): `0B` + raw advert packet; ERR 2 / ERR 3 (`MyMesh.cpp:1332-1361`) | reads flash |
| 18 | `IMPORT_CONTACT` | raw advert packet; len > 98 | OK (handled as if received over the radio on the next loop pass, `BCM.cpp:557-569`, `:964-968`); ERR 6 | via advert handling |
| 19 | `REBOOT` | `"reboot"` | **no reply**; saves pending contacts, then reboots (`MyMesh.cpp:1467-1471`). Without the text: ERR 1 | contacts |
| 20 | `GET_BATT_AND_STORAGE` | – | `BATT_AND_STORAGE` (12): `0C u16 mv u32 used_kb u32 total_kb` (`MyMesh.cpp:1472-1482`). mv is **0** on this board: `PIN_VBAT_READ` is not defined (`ESP32Board.h:133-145`, `variant.ini:1-31`) | no |
| 21 | `SET_TUNING_PARAMS` | `u32 rx_delay×1000`, `u32 airtime_factor×1000` (no length check) | OK (`MyMesh.cpp:1425-1435`) | prefs |
| 22 | `DEVICE_QUERY` | `u8 app_target_ver`; **len ≥ 2** | `DEVICE_INFO` (13), section 6. Just `16` alone gives **ERR 1** | no |
| 23 | `EXPORT_PRIVATE_KEY` | – | `PRIVATE_KEY` (14): `0E [64]` (`MyMesh.cpp:1483-1491`) | no |
| 24 | `IMPORT_PRIVATE_KEY` | `[64]`; len ≥ 65 | OK, then reloads contacts; ERR 6 invalid key; ERR 5 (`MyMesh.cpp:1492-1511`) | identity |
| 25 | `SEND_RAW_DATA` | `i8 path_len`, `[path_len]` path, `[≥4]` payload; len ≥ 6 | OK; ERR 3; ERR 1 if path_len < 0 or too short (`MyMesh.cpp:1512-1527`) | no |
| 26 | `SEND_LOGIN` | `[32]` pubkey, `password…` (15 bytes used) | `SENT` with tag = first 4 pubkey bytes; ERR 2 / ERR 3 (`MyMesh.cpp:1528-1549`, `BCM.cpp:572-605`). Later push 0x85 or 0x86 | no |
| 27 | `SEND_STATUS_REQ` | `[32]` pubkey | `SENT`; ERR 2 / ERR 3. Later push 0x87 (`MyMesh.cpp:1581-1601`) | no |
| 28 | `HAS_CONNECTION` | `[32]` pubkey | OK or ERR 2 (`MyMesh.cpp:1692-1698`) | no |
| 29 | `LOGOUT` | `[32]` pubkey | always OK (`MyMesh.cpp:1699-1702`) | no |
| 30 | `GET_CONTACT_BY_KEY` | `[32]` pubkey (no length check) | `CONTACT` (3), 148 bytes; ERR 2 (`MyMesh.cpp:1324-1331`) | no |
| 31 | `GET_CHANNEL` | `u8 idx`; len ≥ 2 | `CHANNEL_INFO` (18), section 5; ERR 2 if idx ≥ 40 | no |
| 32 | `SET_CHANNEL` | `u8 idx`, `[32]` name, `[16]` secret; len 50-65 | OK; ERR 2 if idx ≥ 40. len ≥ 66 (a 256-bit key) gives **ERR 1** (`MyMesh.cpp:1718-1731`) | channels |
| 33 | `SIGN_START` | – | `SIGN_START` (19): `13 00 u32 8192` (`MyMesh.cpp:1732-1743`) | no |
| 34 | `SIGN_DATA` | data | OK; ERR 4 not started; ERR 3 over 8 KB | no |
| 35 | `SIGN_FINISH` | – | `SIGNATURE` (20): `14 [64]`; ERR 4 | no |
| 36 | `SEND_TRACE_PATH` | `u32 tag`, `u32 auth`, `u8 flags`, `[n]` path; len > 10 | `SENT` (flood 0, the tag); ERR 6; ERR 3 (`MyMesh.cpp:1764-1789`). Later push 0x89 | no |
| 37 | `SET_DEVICE_PIN` | `u32 pin` (0 or 100000-999999) | OK; ERR 6 | prefs |
| 38 | `SET_OTHER_PARAMS` | `u8 manual_add`, optional `u8 telemetry modes`, `u8 advert_loc_policy`, `u8 multi_acks` | OK (`MyMesh.cpp:1443-1458`) | prefs |
| 39 | `SEND_TELEMETRY_REQ` | `[3]` reserved + `[32]` pubkey (len ≥ 36), **or** exactly 4 bytes for self | to a contact: `SENT`, later push 0x8B. **Self (len 4): the reply is push code 0x8B itself** (`MyMesh.cpp:1631-1670`) | no |
| 40 | `GET_CUSTOM_VARS` | – | `CUSTOM_VARS` (21): `15` + `"name:value,…"` text (`MyMesh.cpp:1804-1817`) | no |
| 41 | `SET_CUSTOM_VAR` | `"name:value"`; len ≥ 4 | OK; ERR 6 | no (GPS is compiled out) |
| 42 | `GET_ADVERT_PATH` | `u8` reserved, `[32]` pubkey; len ≥ 34 | `ADVERT_PATH` (22): `16 u32 recv_time u8 path_len [path]`; ERR 2 (`MyMesh.cpp:1844-1864`). Only the 16 most recent adverts are kept (`MyMesh.h:257`) | no |
| 43 | `GET_TUNING_PARAMS` | – | `TUNING_PARAMS` (23): `17 u32 rx×1000 u32 af×1000` | no |
| 50 | `SEND_BINARY_REQ` | `[32]` pubkey, `data…`; len ≥ 34 | `SENT`; later push 0x8C (`MyMesh.cpp:1671-1691`) | no |
| 51 | `FACTORY_RESET` | `"reset"` | the interface is disabled **before** the OK, so **no reply**; the file system is formatted, then a reboot follows 1 s later (`MyMesh.cpp:1916-1928`, `MSI.h:160-164`) | formats flash, slow |
| 52 | `SEND_PATH_DISCOVERY_REQ` | `u8 0`, `[32]` pubkey; len ≥ 34 | `SENT`; later push 0x8D (`MyMesh.cpp:1602-1630`) | no |
| 54 | `SET_FLOOD_SCOPE_KEY` | `u8 0` + optional `[16]` key, or `u8 1` = unscoped | OK (`MyMesh.cpp:1929-1939`) | no (RAM only) |
| 55 | `SEND_CONTROL_DATA` | `u8 subtype` (bit 7 set), data | OK; ERR 3 | no |
| 56 | `GET_STATS` | `u8 type` 0, 1 or 2 | `STATS` (24): type 0 = `18 00 u16 mv u32 uptime_s u16 err_flags u8 queue_len`; type 1 = `18 01 i16 noise_floor i8 rssi i8 snr×4 u32 tx_air_s u32 rx_air_s`; type 2 = `18 02` + 7 × `u32` packet counters; ERR 6 for other types (`MyMesh.cpp:1865-1915`) | no |
| 57 | `SEND_ANON_REQ` | `[32]` pubkey, `data…`; len > 33 | `SENT`; later push 0x8C. Unknown keys get a temporary contact (`MyMesh.cpp:1550-1580`) | no |
| 58 | `SET_AUTOADD_CONFIG` | `u8 bits`, optional `u8 max_hops` | OK | prefs |
| 59 | `GET_AUTOADD_CONFIG` | – | `AUTOADD_CONFIG` (25): `19 u8 bits u8 max_hops` | no |
| 60 | `GET_ALLOWED_REPEAT_FREQ` | – | 26: `1A` + 3 × (`u32 lo_khz`, `u32 hi_khz`) = 433000, 869495, 918000 (`MyMesh.cpp:999-1007`, `:1987-1995`) | no |
| 61 | `SET_PATH_HASH_MODE` | `u8 0`, `u8 mode` 0-2 | OK; ERR 6 | prefs |
| 62 | `SEND_CHANNEL_DATA` | `u8 idx`, `u8 path_len` (0xFF = flood), path, `u16 data_type`, data | OK; ERR 2, 3 or 6 (`MyMesh.cpp:1151-1190`) | no |
| 63 | `SET_DEFAULT_FLOOD_SCOPE` | `[31]` name + `[16]` key, or nothing to clear | OK; ERR 6 | prefs |
| 64 | `GET_DEFAULT_FLOOD_SCOPE` | – | 28: `1C [31] [16]`, or just `1C` if none | no |
| 65 | `SEND_RAW_PACKET` | `u8 priority`, raw packet; len ≥ 4 | OK; ERR 6; ERR 3 | no |

## 3. Unsolicited pushes

Pushes have codes 0x80 and above (`MyMesh.cpp:111-128`). They are written from the radio
receive path, which runs at the start of every main-loop pass, before the command check
(`MyMesh.cpp:2229-2236`).

| Code | Name | Payload after the code byte | When | Source |
|---|---|---|---|---|
| 0x80 | `ADVERT` | `[32]` pubkey | A valid, newer advert from a contact that **is stored**. This includes a contact that was **just auto-added**: `is_new` is never set true for stored contacts | `MyMesh.cpp:353-361`, `BCM.cpp:154-198` |
| 0x81 | `PATH_UPDATED` | `[32]` pubkey | A contact sent us a new return path. Sent without an `isConnected()` check | `MyMesh.cpp:406-412`, `BCM.cpp:328-334` |
| 0x82 | `SEND_CONFIRMED` | `u32 ack`, `u32 round_trip_ms` | The ACK for one of the last 8 sent direct messages arrives (circular table, `MyMesh.h:253`) | `MyMesh.cpp:414-430` |
| 0x83 | `MSG_WAITING` | – | Once per message put in the offline queue (contact, channel or channel data), **even when a full queue dropped it** | `MyMesh.cpp:461-465`, `:572-576`, `:620-624` |
| 0x84 | `RAW_DATA` | `i8 snr×4`, `i8 rssi`, `FF`, payload | A direct `RAW_CUSTOM` packet | `MyMesh.cpp:801-819`, `Mesh.cpp:292-298` |
| 0x85 | `LOGIN_SUCCESS` | `u8 permissions`, `[6]` prefix, then (new servers) `u32 server_time`, `u8 acl`, `u8 fw_level` | Reply to `SEND_LOGIN` | `MyMesh.cpp:680-709` |
| 0x86 | `LOGIN_FAIL` | `00`, `[6]` prefix | Reply to `SEND_LOGIN` | `MyMesh.cpp:703-709` |
| 0x87 | `STATUS_RESPONSE` | `00`, `[6]` prefix, status bytes | Reply to `SEND_STATUS_REQ` | `MyMesh.cpp:710-724` |
| 0x88 | `LOG_RX_DATA` | `i8 snr×4`, `i8 rssi_dbm`, raw packet | **Every packet the LoRa radio receives**, before any parsing or duplicate check, if raw length ≤ 173 (longer ones are skipped without a word) | `MyMesh.cpp:286-297`, `Dispatcher.cpp:197-199` |
| 0x89 | `TRACE_DATA` | `00`, `u8 path_len`, `u8 flags`, `u32 tag`, `u32 auth`, `[path_len]` hashes, `[path_len>>(flags&3)]` SNRs, `i8 final_snr×4` | A trace comes back to us | `MyMesh.cpp:821-849` |
| 0x8A | `NEW_ADVERT` | full contact layout (section 5), 147 bytes | A valid advert from a node that is **not** stored: manual-add mode, over the hop limit, or contacts full | `MyMesh.cpp:353-357`, `BCM.cpp:155-180` |
| 0x8B | `TELEMETRY_RESPONSE` | `00`, `[6]` prefix, CayenneLPP bytes (a compact sensor-data format) | Reply to `SEND_TELEMETRY_REQ` | `MyMesh.cpp:725-735` |
| 0x8C | `BINARY_RESPONSE` | `00`, `u32 tag`, data | Reply to `SEND_BINARY_REQ` / `SEND_ANON_REQ` | `MyMesh.cpp:736-747` |
| 0x8D | `PATH_DISCOVERY_RESPONSE` | `00`, `[6]` prefix, `u8 out_len`, out path, `u8 in_len`, in path | Reply to `SEND_PATH_DISCOVERY_REQ` | `MyMesh.cpp:750-779` |
| 0x8E | `CONTROL_DATA` | `i8 snr×4`, `i8 rssi`, `u8 path_len`, payload | A zero-hop direct `CONTROL` packet with bit 7 set | `MyMesh.cpp:781-799`, `Mesh.cpp:70-76` |
| 0x8F | `CONTACT_DELETED` | `[32]` pubkey | The oldest non-favourite contact was overwritten (only if auto-add bit 0 is set) | `MyMesh.cpp:337-344`, `BCM.cpp:86-101` |
| 0x90 | `CONTACTS_FULL` | – | A new contact could not be stored. It comes **right after** a 0x8A for the same advert | `MyMesh.cpp:346-351`, `BCM.cpp:172-179` |

Notes on the pushes:

- **What one received message produces:** a 0x88 for **every copy** the radio hears (each
  repeater retransmission is heard separately and logged before the duplicate check,
  `Dispatcher.cpp:197-205`). On the first good copy it also produces the queued message
  and one 0x83. Your **own** sent flood messages come back as 0x88 frames when repeaters
  retransmit them, but never as messages: the packet is marked as seen when sent
  (`Mesh.cpp:651`).
- **No push on send failure:** `onSendTimeout()` is empty (`MyMesh.cpp:861`). If no 0x82
  arrives, the client must time out by itself, using `est_timeout_ms` from `SENT`.
- **Channel sends give no ACK push.** Only direct messages to contacts can get 0x82.
- **Responses are matched to one pending request:** every new request clears all the other
  pending ones (`clearPendingReqs()`, `MyMesh.h:163-165`, called at `MyMesh.cpp:1539`,
  `:1570`, `:1590`, …). A response to an older request is dropped without a word.
- **Rates on a busy mesh:** the pushes are limited by LoRa airtime, not by the UART. At the
  default SF8 / 62.5 kHz / CR 5 a 100-byte packet is on air about 0.6 s (Semtech airtime
  formula, 16-symbol preamble assumed [outside source]), so even a saturated channel
  gives **at most about 2 received packets per second**, each one a 0x88 of 3 + up to
  173 bytes. That is under 400 B/s, about 3.5 % of the link. Adverts (0x80/0x8A) come when
  any node adverts. Messages come in bursts: each flood message usually gives several 0x88
  (one per repeater heard) plus one 0x83. A faster radio preset raises all of this in
  proportion.

## 4. Message sync

- **Queue:** RAM only, `OFFLINE_QUEUE_SIZE` = **16** frames in this build (`MyMesh.h:62-64`,
  `:245-246`). It is lost at reboot. FIFO (first in, first out): `SYNC_NEXT_MESSAGE` takes
  the oldest (`MyMesh.cpp:243-255`).
- **When the queue is full** (`MyMesh.cpp:219-241`): the **oldest channel message** (code 8,
  17 or 27) is removed and the new frame is added at the end. If the queue holds **no
  channel message**, the **new frame is dropped**, but 0x83 is still pushed
  (`MyMesh.cpp:459-465`).
- **Cycle:** the radio pushes 0x83 once per queued message. The client sends
  `SYNC_NEXT_MESSAGE` (`0A`) and gets one message frame per command, until it gets
  `NO_MORE_MESSAGES` (`0A`). Note that 10 is both the command code and the "no more"
  reply code (`MyMesh.cpp:15`, `:81`, `:1368-1378`). Since pushes are always sent, a client
  that starts later should sync at start-up without waiting for a 0x83.
- **Frame format** is chosen by `app_target_ver`, which **only `DEVICE_QUERY` sets**
  (`MyMesh.cpp:1023-1024`). `APP_START` does not touch it. It starts at 0 at boot
  (`MyMesh.cpp:869`) and stays at its last value while the radio runs. A client that does
  not send `DEVICE_QUERY` gets whatever an earlier client chose.
- **The format is fixed when the message arrives**, not when it is synced
  (`MyMesh.cpp:432-459`, `:545-570`). Messages queued before `DEVICE_QUERY` set version 3
  stay in the old format.

Message frame layouts (`MyMesh.cpp:432-458`, `:545-569`, `:592-618`):

| Code | Name | Layout |
|---|---|---|
| 7 | `CONTACT_MSG_RECV` (version < 3) | `07 [6]prefix u8 path_len u8 txt_type u32 sender_ts [4 signer prefix if txt_type 2] text…` |
| 16 | `CONTACT_MSG_RECV_V3` (version ≥ 3) | `10 i8 snr×4 00 00 [6]prefix u8 path_len u8 txt_type u32 sender_ts [4 if txt_type 2] text…` |
| 8 | `CHANNEL_MSG_RECV` (version < 3) | `08 u8 channel_idx u8 path_len 00 u32 sender_ts text…` |
| 17 | `CHANNEL_MSG_RECV_V3` (version ≥ 3) | `11 i8 snr×4 00 00 u8 channel_idx u8 path_len 00 u32 sender_ts text…` |
| 27 | `CHANNEL_DATA_RECV` (always this format) | `1B i8 snr×4 00 00 u8 channel_idx u8 path_len u16 data_type u8 data_len [data]` |

- `path_len` is the packet's encoded path byte (hop count in bits 0-5, hash size − 1 in
  bits 6-7, `Packet.h:79-81`) for flood packets, and **0xFF for direct** packets.
- `txt_type`: 0 plain, 1 CLI data, 2 signed plain (`TxtDataHelpers.h:6-8`).
- Channel text is `"<sender name>: <message>"`: the sender name is part of the text, not a
  separate field (`BCM.cpp:492`).
- `sender_ts` is the **sender's** clock, which may be wrong (`BCM.cpp:231`).
- Text has no terminating zero, and is cut so that the frame fits 176 bytes
  (`MyMesh.cpp:453-458`). Message text is at most 160 bytes (`BCM.h:8`, `BCM.cpp:422`).

## 5. Contacts and channels

### Contact layout (147 bytes + code = 148-byte frame) (`MyMesh.cpp:166-187`)

`code`, `[32]` pubkey, `u8 type` (0 none, 1 chat, 2 repeater, 3 room, 4 sensor,
`AdvertDataHelpers.h:7-11`), `u8 flags` (bit 0 = favourite), `u8 out_path_len` (0xFF =
unknown), `[64]` out_path, `[32]` name (zero-padded, `strzcpy`), `u32
last_advert_timestamp` (their clock), `i32 lat×1e6`, `i32 lon×1e6`, `u32 lastmod` (our
clock). Used by `CONTACT` (3), `NEW_ADVERT` (0x8A) and `GET_CONTACT_BY_KEY`.

### Contact sync (`MyMesh.cpp:1191-1211`, `:2202-2227`)

1. Client: `04` or `04 u32 since`.
2. Radio: `CONTACTS_START` `02 u32 count`. The count is the **total** number of contacts,
   **not** the number that pass the `since` filter (`MyMesh.cpp:1203`).
3. Radio: one `CONTACT` (3) per stored contact with `lastmod > since`, **one per main-loop
   pass, with no pacing** (`isWriteBusy()` is always false). 350 contacts are about
   350 × 151 = 52,850 bytes, about **4.6 s of unbroken 115200 traffic**.
4. Radio: `END_OF_CONTACTS` `04 u32 most_recent_lastmod`. This is **0 if no contact
   passed the filter** (`MyMesh.cpp:1210`, `:2218-2221`): do not store it as the next
   `since`.

- A new frame from the client is handled **instead of** sending the next contact in that
  pass (`MyMesh.cpp:2204-2208`). Commands and pushes can therefore come between contacts.
- A second `GET_CONTACTS` during a sync gives ERR 4. `APP_START` aborts a running sync
  with no `END_OF_CONTACTS` (`MyMesh.cpp:1050`).
- The sync walks the live table (`BCM.cpp:944-953`). Contacts added or removed during the
  sync can be skipped or sent twice.
- Limits: 350 stored contacts + 8 hidden temporary slots for anonymous requests
  (`BCM.h:41`, `:64`, `:176`). `DEVICE_INFO` reports `MAX_CONTACTS / 2` = **175**
  (`MyMesh.cpp:1029`), so the client must double it.
- Auto-add (default `manual_add_contacts` = 0, `NodePrefs.h:21`) stores every advert's node
  until the table is full. Then each new advert gives 0x8A + 0x90, unless auto-add bit 0
  allows overwriting (`BCM.cpp:86-101`).
- Every advert from a stored contact also **writes its raw advert to flash** at once
  (`BCM.cpp:188`, `DataStore.cpp:581-594`: one file per contact under `/bl/`), and an
  updated contact schedules the 5-s lazy rewrite of `/contacts3` (`MyMesh.cpp:389`).

### Channels (`BCM.cpp:877-921`, `MyMesh.cpp:1703-1731`)

- **40 slots** (0-39). Slot 0 is preset to "Public" with the well-known key
  (`MyMesh.cpp:109`, `:973`), then the saved channels are loaded over it (`:974`).
- `GET_CHANNEL idx` reply: `12 u8 idx [32] name [16] secret` = **50 bytes**.
- **Empty slots are not errors.** `getChannel()` returns true for every idx < 40
  (`BCM.cpp:895-901`). An empty slot replies with a name whose first byte is 0 and a
  secret of 16 zero bytes. Only idx ≥ 40 gives ERR 2.
- The name is written with `strcpy()` into the shared output buffer, and the 32-byte field
  is then skipped (`MyMesh.cpp:1710-1711`). The bytes **after the name's zero are left
  over from the previous frame**, not zeros. Read the name only up to its first zero byte.
- Sending to an empty slot is **accepted** (OK) and transmits with an all-zero key
  (`MyMesh.cpp:1143-1146`).
- Only 128-bit keys can be set; a 66-byte or longer `SET_CHANNEL` gives ERR 1.

## 6. Device and self info, start-up sequence

### `DEVICE_INFO` (13), the reply to `DEVICE_QUERY` (`MyMesh.cpp:1023-1042`): 82 bytes

| Offset | Field | Value on this radio |
|---|---|---|
| 0 | code | 0x0D |
| 1 | `FIRMWARE_VER_CODE` | 13 |
| 2 | max contacts ÷ 2 | 175 |
| 3 | max channels | 40 |
| 4 | `u32 ble_pin` | prefs value, normally 0 |
| 8 | `[12]` build date, zero-padded | `"14 Aug 2026"` |
| 20 | `[40]` manufacturer, zero-padded | `"Xiao S3 WIO"` (`XiaoS3WIOBoard.h:10-12`) |
| 60 | `[20]` firmware version, zero-padded | `"v1.17.1"` |
| 80 | client repeat enabled | 0 or 1 |
| 81 | path hash mode | 0-2 |

### `SELF_INFO` (5), the reply to `APP_START` (`MyMesh.cpp:1043-1084`): 58 bytes + name

| Offset | Field |
|---|---|
| 0 | code 0x05 |
| 1 | advert type, always 1 (chat) |
| 2 | `i8` tx power dBm (22 by default) |
| 3 | max tx power, 22 |
| 4 | `[32]` public key |
| 36 | `i32 lat×1e6`, `i32 lon×1e6` |
| 44 | `u8 multi_acks`, `u8 advert_loc_policy`, `u8 telemetry modes` (env<<4 \| loc<<2 \| base), `u8 manual_add_contacts` |
| 48 | `u32 freq` in kHz (e.g. 869618), `u32 bw` in Hz (e.g. 62500) |
| 56 | `u8 sf`, `u8 cr` |
| 58 | node name, **no terminating zero**, the rest of the frame |

The default node name is the first 4 public-key bytes as 8 hex digits
(`MyMesh.cpp:918-921`), unless a name has been saved.

### Start-up sequence

The firmware **imposes no order and no handshake** (pushes start at `main.cpp:233`
regardless). A robust client does this:

1. Wait for the radio, ignore and discard boot text, and resync on `'>'`.
2. `DEVICE_QUERY` `16 03` → `DEVICE_INFO`. This sets version 3 message frames. Retry
   every second or so until it answers, because boot time is unknown.
3. `APP_START` `01` + 7 zero bytes + app name → `SELF_INFO`.
4. `GET_DEVICE_TIME`; if the client knows a later time, `SET_DEVICE_TIME`. An earlier time
   is refused (ERR 6).
5. `GET_CONTACTS` (with `since` if the client keeps a copy).
6. `GET_CHANNEL` 0…39 as needed.
7. `SYNC_NEXT_MESSAGE` until `NO_MORE_MESSAGES`, then again after every 0x83.

## 7. Other things that can surprise a client

- **Pushes can arrive between a command and its reply.** The reply itself is written in
  the same loop pass that reads the command and is never split, but any number of pushes
  (0x88 especially) can come before it. A client must match replies by code, not by
  "next frame". The self-telemetry reply **uses push code 0x8B** (`MyMesh.cpp:1651-1670`).
- **Commands with no reply at all:** `REBOOT` and `FACTORY_RESET` (`MyMesh.cpp:1467-1471`,
  `:1916-1928`). Both are followed by the ROM boot text.
- **Clock:** the internal clock starts at **2024-05-15 (1715770351)** after power-on
  (`ESP32Board.h:203-212`), and is then moved to the newest contact `lastmod` + 1
  (`MyMesh.cpp:972`, `BCM.cpp:58-68`). A soft reset keeps the time. An I2C real-time-clock
  chip is used if one is found (`target.cpp:15-16`). `SET_DEVICE_TIME` only moves the
  clock forward, so a clock bootstrapped from a wrong future `lastmod` **cannot be moved
  back**.
- **Time values the radio makes up:** `lastmod` and `ADVERT_PATH.recv_time` use the radio's
  clock; message timestamps are the sender's. CLI data sends use the radio's clock and
  ignore the client's timestamp (`MyMesh.cpp:1103`).
- **While the radio transmits** the mesh code waits, but `MyMesh::loop()` still handles
  commands (`Dispatcher.cpp:86-127`, `MyMesh.cpp:2229-2236`). `SENT` / OK mean "queued",
  not "on air". Sends can be delayed by the airtime budget (`Dispatcher.cpp:94-106`).
- **Flash writes block the loop** (prefs, channels, the 5-s lazy contact rewrite of up to
  350 × 152 = 53,200 bytes, one advert file per received contact advert). During a write
  no frame is read or sent. The UART still receives into its 256-byte buffer
  [outside source, see section 1]. **[check on hardware]**: how long the writes take. A
  client should not send more than one command at a time.
- **Short frames read stale data** for commands with no length check (codes 11, 15, 16,
  21, 30, 38, 58; `MyMesh.cpp:1302`, `:1312`, `:1324`, `:1379`, `:1425`, `:1443`, `:1974`).
  A short `SEND_CHANNEL_TXT_MSG` (under 7 bytes) gives a negative text length to `memcpy`
  (`MyMesh.cpp:1138-1145`, `BCM.cpp:496-497`), which can crash the radio. Always send full
  frames.
- **Misleading error codes:** a too-long direct message gives ERR 3 (`TABLE_FULL`); a
  channel send that fails for lack of a free packet gives ERR 2 (`NOT_FOUND`).
- **Single frames over 176 bytes are never sent** (`ASI.cpp:25-28`): long `CUSTOM_VARS`,
  long `TRACE` results and long raw packets are dropped silently.
- **The display/button UI shares the radio:** a button press can send an advert
  (`UITask.cpp:459-466`) or enter CLI rescue mode (`UITask.cpp:897-903`).

## Checklist for the stand-in

- C-01 Frame client→radio as `'<' lenLo lenHi payload`, radio→client as `'>' lenLo lenHi payload`; no checksum (`ASI.cpp:30-36`, `:45-58`).
- C-02 Ignore every byte except `'<'` while idle (`ASI.cpp:45-49`).
- C-03 Take the two bytes after `'<'` as the length whatever they are; length 0 returns to idle (`ASI.cpp:50-57`).
- C-04 No inter-byte timeout: a partial frame waits for ever and absorbs the next bytes (`ASI.cpp:59-69`).
- C-05 Incoming length > 176: read all of it, keep the first 176 and process those (`ASI.cpp:60-66`).
- C-06 Handle at most one command per loop pass; leave later bytes buffered (`ASI.cpp:64-68`, `MyMesh.cpp:2202-2205`).
- C-07 Never send a frame over 176 bytes; drop it silently (`ASI.cpp:25-28`).
- C-08 Send pushes whether or not any client has said hello (`ASI.cpp:16-18`, `MSI.h:117-132`).
- C-09 On every simulated reset, emit a few hundred bytes of ASCII boot text before any frame [outside source; `main.cpp:117-233`].
- C-10 Answer nothing until start-up is done; drop bytes sent before then (`main.cpp:227-233`).
- C-11 Unknown command codes, and known codes below their minimum length, give `01 01` (`MyMesh.cpp:2010-2012`).
- C-12 `DEVICE_QUERY` needs a version byte; `16` alone gives ERR 1; the reply is the 82-byte `DEVICE_INFO` (`MyMesh.cpp:1023-1042`).
- C-13 `DEVICE_INFO` reports 175 (= 350 / 2) contacts and 40 channels (`MyMesh.cpp:1029-1030`).
- C-14 `APP_START` needs ≥ 8 bytes; the reply is `SELF_INFO` with the name unterminated at the end (`MyMesh.cpp:1043-1084`).
- C-15 `APP_START` does not change the message format and aborts a running contact sync (`MyMesh.cpp:1050`).
- C-16 Only `DEVICE_QUERY` sets `app_target_ver`; it stays set across clients until reboot (`MyMesh.cpp:869`, `:1024`).
- C-17 Version ≥ 3 queues messages as codes 16/17 with SNR; below 3, as 7/8; channel data is always 27 (`MyMesh.cpp:435-442`, `:548-555`, `:601`).
- C-18 The format is fixed when a message is queued, not when it is synced (`MyMesh.cpp:432-459`).
- C-19 Push 0x83 once per queued message (`MyMesh.cpp:461-465`).
- C-20 The offline queue holds 16 frames and is lost at reboot (`MyMesh.h:62-64`).
- C-21 Queue full: drop the oldest channel message; if there is none, drop the new message but still push 0x83 (`MyMesh.cpp:219-241`).
- C-22 `SYNC_NEXT_MESSAGE` returns the oldest queued frame, or `0A` when empty (`MyMesh.cpp:1368-1378`).
- C-23 Channel message text is `"<sender>: <text>"` with no separate sender field (`BCM.cpp:492`).
- C-24 `path_len` in message frames is the encoded path byte for flood, 0xFF for direct (`MyMesh.cpp:445`, `:559`).
- C-25 Push 0x88 (`snr×4`, `rssi`, raw packet) for every received packet copy, before duplicate checks, if ≤ 173 bytes (`MyMesh.cpp:286-297`, `Dispatcher.cpp:197-199`).
- C-26 Push 0x88 for repeaters' echoes of our own sent floods, but never deliver them as messages (`Dispatcher.cpp:197-199`, `Mesh.cpp:651`).
- C-27 A newer advert from a stored contact, including one just auto-added, pushes 0x80 with the 32-byte key only (`MyMesh.cpp:357-361`, `BCM.cpp:154-198`).
- C-28 An advert from a node that is not stored pushes 0x8A with the full 147-byte contact (`MyMesh.cpp:355-356`, `BCM.cpp:155-180`).
- C-29 Contacts full: push 0x8A then 0x90 for each new advert (`BCM.cpp:172-179`).
- C-30 Ignore replayed adverts (timestamp ≤ the stored one) and duplicate copies (`BCM.cpp:131-134`, `Mesh.cpp:265-266`).
- C-31 `GET_CONTACTS`: `02 u32 total_count` (unfiltered), then one 148-byte `03` frame per contact with `lastmod > since`, then `04 u32 newest_lastmod` (`MyMesh.cpp:1191-1211`, `:2206-2223`).
- C-32 `END_OF_CONTACTS` carries 0 when no contact passed the filter (`MyMesh.cpp:1210`).
- C-33 Stream contacts back to back with no pacing; commands and pushes may come between them (`MyMesh.cpp:2202-2223`, `ASI.cpp:20-22`).
- C-34 A second `GET_CONTACTS` during a sync gives ERR 4 (`MyMesh.cpp:1192-1193`).
- C-35 `GET_CHANNEL` for an empty slot under 40 returns a 50-byte `CHANNEL_INFO` with an empty name and a zero key; only idx ≥ 40 gives ERR 2 (`BCM.cpp:895-901`, `MyMesh.cpp:1703-1717`).
- C-36 In `CHANNEL_INFO`, fill the name field after its zero byte with leftover bytes, not zeros (`MyMesh.cpp:1710-1711`).
- C-37 Slot 0 starts as "Public" (`MyMesh.cpp:973`).
- C-38 `SEND_CHANNEL_TXT_MSG` to any idx < 40 replies OK, even for an empty slot (`MyMesh.cpp:1143-1146`).
- C-39 `SEND_TXT_MSG` replies `SENT` (flood flag, expected ACK, timeout); unknown contact gives ERR 2; text over 160 bytes gives ERR 3 (`MyMesh.cpp:1085-1130`, `BCM.cpp:422`).
- C-40 Push 0x82 (`ack`, `trip_ms`) only when the ACK arrives; never push anything on timeout (`MyMesh.cpp:414-430`, `:861`).
- C-41 `SET_DEVICE_TIME` with an earlier time gives ERR 6 (`MyMesh.cpp:1240-1249`).
- C-42 The clock starts at 1715770351 at power-on, then jumps to the newest contact `lastmod` + 1 (`ESP32Board.h:203-212`, `BCM.cpp:58-68`).
- C-43 `REBOOT "reboot"` and `FACTORY_RESET "reset"` give no reply, then boot text (`MyMesh.cpp:1467-1471`, `:1916-1928`).
- C-44 Self telemetry (`27`… exactly 4 bytes, code 39) is answered with push code 0x8B (`MyMesh.cpp:1651-1670`).
- C-45 `GET_BATT_AND_STORAGE` reports 0 mV on this board (`ESP32Board.h:133-145`).
- C-46 Pushes can come before the reply to a pending command (`MyMesh.cpp:2229-2236`).
- C-47 A new request clears every other pending request; late responses to older ones are dropped (`MyMesh.h:163-165`).
- C-48 Optionally stall the loop for a flash write after prefs, channel or contact changes (contacts 5 s later) (`MyMesh.cpp:107`, `:2238-2242`).
- C-49 Messages are formatted when they arrive, by the APP_START version of that moment: until a client asks for version 3, they queue in the old layouts (codes 7 and 8, no SNR), and a client that connects later gets those first (`MyMesh.cpp:435-441`, `:548-554`, `:869`). Seen on the real Mega STE 2026-12-14: MESHCHAT ignored them and asked again every 5 s.
