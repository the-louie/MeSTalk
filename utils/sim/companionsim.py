#!/usr/bin/env python3
"""A stand-in for a MeshCore companion radio (XIAO ESP32S3 + Wio-SX1262, stock
Xiao_S3_WIO_companion_radio_serial), for MESTALK.PRG under Hatari or on a real
Atari through a serial port.

It behaves as stock MeshCore a366955c does on its UART; every behaviour is a
checklist item C-nn in docs/firmware-behaviour.md, which cites the firmware
source. In short: frames from the client are '<' + length (16-bit LE) +
frame, to the client '>' + length + frame, with the firmware's own framing
quirks (no resync, no timeout); ASCII boot text at every reset; pushes from
start-up on, whether or not a client said hello; a raw-packet report (0x88)
for every packet heard; adverts; a 16-frame offline queue; contacts streamed
back to back; 40 channel slots; replies paced at the line rate.

    # Hatari on this machine, through a FIFO pair
    ./companionsim.py --fifo-in /tmp/rs232-in --fifo-out /tmp/rs232-out
    # a pty, or a real serial port
    ./companionsim.py --pty
    ./companionsim.py --serial /dev/ttyAMA0 --baud 115200
    # a busy mesh: 120 packets heard a minute, 350 contacts, random chat
    ./companionsim.py --pty --busy 120 --contacts 350 --chatter 6

Log lines on stderr: "<- NAME" for each command received, "-> NAME" for
each frame sent (0x88 reports are counted, not logged one by one).
"""
import argparse
import hashlib
import os
import random
import select
import struct
import sys
import time

MAX_FRAME = 176                                   # MAX_FRAME_SIZE
MAX_RAW = 173                                     # longest packet reported by 0x88 (C-25)
MAX_CONTACTS, MAX_CHANNELS, QUEUE_SIZE = 350, 40, 16
MAX_TEXT = 160

# Commands (client to radio)
CMD = {1: "APP_START", 2: "SEND_TXT_MSG", 3: "SEND_CHANNEL_TXT_MSG", 4: "GET_CONTACTS",
       5: "GET_DEVICE_TIME", 6: "SET_DEVICE_TIME", 7: "SEND_SELF_ADVERT", 8: "SET_ADVERT_NAME",
       10: "SYNC_NEXT_MESSAGE", 11: "SET_RADIO_PARAMS", 12: "SET_RADIO_TX_POWER",
       19: "REBOOT", 20: "GET_BATT_AND_STORAGE", 22: "DEVICE_QUERY", 30: "GET_CONTACT_BY_KEY",
       13: "RESET_PATH", 15: "REMOVE_CONTACT", 31: "GET_CHANNEL", 32: "SET_CHANNEL",
       51: "FACTORY_RESET", 54: "SET_FLOOD_SCOPE_KEY", 63: "SET_DEFAULT_FLOOD_SCOPE",
       64: "GET_DEFAULT_FLOOD_SCOPE"}
# Responses and pushes (radio to client)
OK, ERR, CONTACTS_START, CONTACT, END_OF_CONTACTS, SELF_INFO, SENT = 0, 1, 2, 3, 4, 5, 6
CONTACT_MSG_RECV, CHANNEL_MSG_RECV, CURR_TIME, NO_MORE_MESSAGES = 7, 8, 9, 10
BATT_AND_STORAGE, DEVICE_INFO, CONTACT_MSG_RECV_V3, CHANNEL_MSG_RECV_V3, CHANNEL_INFO = 12, 13, 16, 17, 18
PUSH_ADVERT, PUSH_PATH_UPDATED, PUSH_SEND_CONFIRMED, PUSH_MSG_WAITING = 0x80, 0x81, 0x82, 0x83
PUSH_LOG_RX_DATA, PUSH_NEW_ADVERT, PUSH_CONTACTS_FULL = 0x88, 0x8A, 0x90
RESP = {0: "OK", 1: "ERR", 2: "CONTACTS_START", 3: "CONTACT", 4: "END_OF_CONTACTS",
        5: "SELF_INFO", 6: "SENT", 7: "CONTACT_MSG_RECV", 8: "CHANNEL_MSG_RECV",
        9: "CURR_TIME", 10: "NO_MORE_MESSAGES", 12: "BATT_AND_STORAGE", 13: "DEVICE_INFO",
        28: "DEFAULT_FLOOD_SCOPE", 16: "CONTACT_MSG_RECV_V3", 17: "CHANNEL_MSG_RECV_V3", 18: "CHANNEL_INFO",
        0x80: "ADVERT", 0x81: "PATH_UPDATED", 0x82: "SEND_CONFIRMED", 0x83: "MSG_WAITING",
        0x88: "LOG_RX_DATA", 0x8A: "NEW_ADVERT", 0x90: "CONTACTS_FULL"}
E_UNSUPPORTED, E_NOT_FOUND, E_TABLE_FULL, E_BAD_STATE, E_ILLEGAL_ARG = 1, 2, 3, 4, 6
TXT_PLAIN, TXT_CLI = 0, 1
FIRMWARE_VER_CODE = 13
MAX_TX_POWER = 22
BOOT_CLOCK = 1715770351                           # ESP32Board.h: the clock at power-on (C-42)
# The ESP32-S3 ROM's banner on UART0 = D6 at every reset (C-09). The exact text is
# not in the MeshCore source [check on hardware]; this is the ROM's usual one.
BOOT_TEXT = (b"ESP-ROM:esp32s3-20210327\r\nBuild:Mar 27 2021\r\n"
             b"rst:0x1 (POWERON),boot:0x8 (SPI_FAST_FLASH_BOOT)\r\n"
             b"SPIWP:0xee\r\nmode:DIO, clock div:1\r\nload:0x3fce3808,len:0x44c\r\n"
             b"load:0x403c9700,len:0xbe4\r\nload:0x403cc700,len:0x2a68\r\n"
             b"entry 0x403c98d4\r\n")
BOOT_SECONDS = 1.5          # start-up until the first answer (C-10) [check on hardware]
FLASH_PREFS = 0.05          # loop stall for a prefs or channel write (C-48) [check on hardware]
FLASH_CONTACTS = 0.3        # loop stall for the lazy contacts rewrite, 5 s after a change


def zpad(s: str, n: int) -> bytes:
    """strzcpy into an n-byte field: at most n-1 bytes, NUL-padded."""
    b = s.encode()[: n - 1]
    return b + bytes(n - len(b))


class Contact:
    def __init__(self, name: str, key: bytes, lastmod: int, kind: int = 1):
        self.name, self.key, self.lastmod, self.kind = name, key, lastmod, kind
        self.advert_ts = lastmod
        self.path_len = 0xFF                      # OUT_PATH_UNKNOWN until a route is learnt


def key_for(seed: int) -> bytes:
    if seed < 100:                                # the original few, as before
        return bytes((seed * 37 + i * 11) & 0xFF for i in range(32))
    return hashlib.sha256(seed.to_bytes(4, "big")).digest()


NAMES = ["Kalle", "Mia", "Oskar", "Lisa", "Nils", "Sara", "Erik", "Elin", "Johan", "Anna-Karin",
         "Repeater Taberg", "Rep Vista", "Rep Ekhagen", "Rum Jkpg", "Rep Huskvarna", "Sensor Vättern"]
CHATTER = ["hej alla", "någon ute ikväll?", "hör dig fint", "testar ny antenn", "73!",
           "vilken repeater går du via?", "SNR +6 här", "kallt ute idag", "ok, tack!",
           "ser 4 hopp till Vista", "hallå från Huskvarna", "är det nån som hör mig?"]

# The scripted chat: (seconds after APP_START, kind, where, sender, text).
# kind "chan": where = channel index; kind "direct": where = contact index.
SCRIPT = [
    (1.0, "chan", 0, "Kalle", "hej allihop"),
    (2.0, "direct", 0, None, "hello from Anna"),
    (3.0, "chan", 1, "Bertil", "test på kanal 2"),
]


class Radio:
    """The companion's state and its answers. handle() takes one frame from
    the client and returns the frames to send back; tick() returns pushes
    that are due. Both run once per main-loop pass, pushes first (C-46).

    busy: packets heard a minute (each a 0x88; a fifth of them adverts).
    chatter: random channel messages a minute, from start-up on.
    loss: share of direct sends that never get their ACK (C-40).
    The defaults (0) keep a quiet mesh for unit tests; main() turns them up."""

    def __init__(self, name="Stand-in radio", script=SCRIPT, clock=time.time, busy=0.0,
                 chatter=0.0, loss=0.0, contacts=3, seed=1, booted=False):
        self.clock = clock
        self.rng = random.Random(seed)
        self.busy, self.chatter, self.loss = busy, chatter, loss
        self.name = name
        self.key = key_for(1)
        self.lat, self.lon = 57782000, 14161000          # degrees x 1e6
        self.freq, self.bw, self.sf, self.cr = 869525, 62500, 8, 8
        self.tx_power = 22
        self.manual_add = 0
        self.channels = [("Public", bytes(16)), ("Jkpg", bytes(range(16)))]
        self.default_scope, self.scope_key = None, None   # flood scope: kept, and this session's
        self.channels += [("", bytes(16))] * (MAX_CHANNELS - len(self.channels))
        self.contacts = [Contact("Anna", key_for(2), 1765400000),
                         Contact("Bertil", key_for(3), 1765400100),
                         Contact("Cecilia", key_for(4), 1765400200)]
        for i in range(3, contacts):
            n = NAMES[i % len(NAMES)] + ("" if i < len(NAMES) + 3 else f" {i}")
            self.contacts.append(Contact(n, key_for(100 + i), 1765400200 + i * 60,
                                         2 if n.startswith("Rep") else 1))
        self.strangers = [Contact(f"Nod {i}", key_for(5000 + i), 0) for i in range(40)]
        self.script = list(script)
        self.last_out = b""                               # leftover bytes for CHANNEL_INFO (C-36)
        self.log = []
        self.rx_reports = 0
        self.boot()
        if booted:                                        # on long before the client
            self.ready_at, self.boot_text = 0.0, False
            self.next_packet -= BOOT_SECONDS
            self.next_chat -= BOOT_SECONDS

    def boot(self, wipe=False):
        """Power-on or reboot: RAM state is lost (C-20), the clock restarts (C-42)."""
        if wipe:
            self.name = self.key[:4].hex()
            self.contacts, self.channels = [], [("Public", bytes(16))] + [("", bytes(16))] * 39
        t = self.clock()
        self.booted = t
        self.ready_at = t + BOOT_SECONDS
        newest = max([c.lastmod for c in self.contacts], default=0)
        self.base = max(BOOT_CLOCK, newest + 1)          # the radio's clock at boot
        self.ver = 0                                      # DEVICE_QUERY's app_target_ver (C-16)
        self.queue = []                                   # the offline queue
        self.started = None                               # clock at the first APP_START
        self.acks = []                                    # (due, ack, trip_ms)
        self.next_ack = 0x1000
        self.echoes = []                                  # (due, raw) repeats of our sends
        self.sync = None                                  # contacts left to stream
        self.sync_newest = 0
        self.stall_until = 0.0
        self.contacts_dirty = None                        # when the lazy write is due
        self.next_packet = t + BOOT_SECONDS + self._gap(self.busy)
        self.next_chat = t + BOOT_SECONDS + self._gap(self.chatter)
        self.boot_text = True                             # run() sends BOOT_TEXT

    def _gap(self, per_min):
        return self.rng.expovariate(per_min / 60.0) if per_min > 0 else float("inf")

    def now(self) -> int:
        return self.base + int(self.clock() - self.booted)

    def ready(self) -> bool:
        return self.clock() >= self.ready_at

    # --- frames to the client

    def self_info(self) -> bytes:
        return (bytes([SELF_INFO, 1, self.tx_power, MAX_TX_POWER]) + self.key +
                struct.pack("<ii", self.lat, self.lon) + bytes([0, 0, 0, self.manual_add]) +
                struct.pack("<II", self.freq, self.bw) + bytes([self.sf, self.cr]) +
                self.name.encode())

    def device_info(self) -> bytes:
        return (bytes([DEVICE_INFO, FIRMWARE_VER_CODE, MAX_CONTACTS // 2, MAX_CHANNELS]) +
                struct.pack("<I", 0) + zpad("14 Aug 2026", 12) +
                zpad("Stand-in (companionsim)", 40) + zpad("v1.19.0-sim", 20) + bytes([0, 0]))

    def contact(self, c: Contact, code=CONTACT) -> bytes:
        return (bytes([code]) + c.key + bytes([c.kind, 0, c.path_len]) + bytes(64) + zpad(c.name, 32) +
                struct.pack("<IiiI", c.advert_ts, 57700000, 14100000, c.lastmod))

    def snr4(self):
        return self.rng.randint(-40, 40) & 0xFF

    def raw_report(self, raw: bytes) -> list:
        """0x88 for one packet heard, if it fits (C-25)."""
        if len(raw) > MAX_RAW:
            return []
        self.rx_reports += 1
        return [bytes([PUSH_LOG_RX_DATA, self.snr4(), self.rng.randint(-120, -60) & 0xFF]) + raw]

    def raw_packet(self, n: int) -> bytes:
        return bytes([self.rng.randrange(256)]) + bytes([self.rng.randint(0, 6)]) + \
            self.rng.randbytes(max(0, n - 2))

    def channel_msg(self, idx: int, text: str, ts: int) -> bytes:
        head = bytes([CHANNEL_MSG_RECV_V3, self.snr4(), 0, 0]) if self.ver >= 3 else bytes([CHANNEL_MSG_RECV])
        f = head + bytes([idx, self.rng.randint(0, 4), TXT_PLAIN]) + struct.pack("<I", ts) + text.encode()
        return f[:MAX_FRAME]

    def contact_msg(self, c: Contact, text: str, ts: int) -> bytes:
        head = bytes([CONTACT_MSG_RECV_V3, 40, 0, 0]) if self.ver >= 3 else bytes([CONTACT_MSG_RECV])
        f = head + c.key[:6] + bytes([0xFF, TXT_PLAIN]) + struct.pack("<I", ts) + text.encode()
        return f[:MAX_FRAME]

    def enqueue(self, frame: bytes) -> list:
        """Into the offline queue (C-20, C-21), then MSG_WAITING (C-19)."""
        if len(self.queue) >= QUEUE_SIZE:
            chan = [i for i, q in enumerate(self.queue) if q[0] in (CHANNEL_MSG_RECV, CHANNEL_MSG_RECV_V3, 27)]
            if chan:
                del self.queue[chan[0]]
                self.queue.append(frame)
            self.log.append("   queue full: " + ("oldest channel message dropped" if chan else "message dropped"))
        else:
            self.queue.append(frame)
        return [bytes([PUSH_MSG_WAITING])]

    def heard_message(self, frame: bytes, size: int) -> list:
        """A message arriving: one 0x88 per copy heard, then the queued frame (C-25)."""
        out = []
        for _ in range(self.rng.randint(1, 3)):
            out += self.raw_report(self.raw_packet(size))
        return out + self.enqueue(frame)

    def advert(self) -> list:
        """A node adverts (C-27..C-30)."""
        pool = self.contacts + self.strangers
        c = pool[self.rng.randrange(len(pool))]
        out = self.raw_report(self.raw_packet(110))
        c.advert_ts = max(c.advert_ts, self.now()) + 1
        if c in self.contacts:
            c.lastmod = self.now()
            self.contacts_dirty = self.contacts_dirty or self.clock() + 5
            return out + [bytes([PUSH_ADVERT]) + c.key]
        if self.manual_add or len(self.contacts) >= MAX_CONTACTS:
            out.append(self.contact(c, PUSH_NEW_ADVERT))
            if not self.manual_add:
                out.append(bytes([PUSH_CONTACTS_FULL]))
            return out
        self.strangers.remove(c)
        c.lastmod = self.now()
        self.contacts.append(c)
        self.contacts_dirty = self.contacts_dirty or self.clock() + 5
        return out + [bytes([PUSH_ADVERT]) + c.key]

    # --- commands

    def handle(self, f: bytes) -> list:
        if not f:
            return []
        code = f[0]
        self.log.append("<- " + CMD.get(code, f"CMD {code}"))
        err = lambda e: [bytes([ERR, e])]
        if code == 22:                                    # DEVICE_QUERY (C-12)
            if len(f) < 2:
                return err(E_UNSUPPORTED)
            self.ver = f[1]
            return [self.device_info()]
        if code == 1:                                     # APP_START (C-14, C-15)
            if len(f) < 8:
                return err(E_UNSUPPORTED)
            self.sync = None
            if self.started is None:
                self.started = self.clock()
            return [self.self_info()]
        if code == 4:                                     # GET_CONTACTS (C-31..C-34)
            if self.sync is not None:
                return err(E_BAD_STATE)
            since = struct.unpack("<I", f[1:5])[0] if len(f) >= 5 else 0
            self.sync = [c for c in self.contacts if c.lastmod > since]
            self.sync_newest = 0
            return [bytes([CONTACTS_START]) + struct.pack("<I", len(self.contacts))]
        if code == 30 and len(f) >= 33:                   # GET_CONTACT_BY_KEY
            who = [c for c in self.contacts if c.key == f[1:33]]
            return [self.contact(who[0])] if who else err(E_NOT_FOUND)
        if code == 54 and len(f) >= 2:                    # SET_FLOOD_SCOPE_KEY (session only)
            self.scope_key = bytes(f[2:18]) if f[1] == 0 and len(f) >= 18 else None
            return [bytes([OK])]
        if code == 63:                                    # SET_DEFAULT_FLOOD_SCOPE (kept)
            if len(f) >= 1 + 31 + 16:
                name = f[1:32].split(b"\0")[0]
                if not 0 < len(name) < 31:
                    return err(E_ILLEGAL_ARG)
                self.default_scope = (name, bytes(f[32:48]))
            else:
                self.default_scope = None
            self.stall_until = self.clock() + FLASH_PREFS
            return [bytes([OK])]
        if code == 64:                                    # GET_DEFAULT_FLOOD_SCOPE
            if self.default_scope:
                return [bytes([28]) + self.default_scope[0].ljust(31, b"\0") + self.default_scope[1]]
            return [bytes([28])]
        if code in (13, 15) and len(f) >= 33:             # RESET_PATH, REMOVE_CONTACT
            who = [c for c in self.contacts if c.key == f[1:33]]
            if not who:
                return err(E_NOT_FOUND)
            if code == 13:
                who[0].path_len = 0xFF
            else:
                self.contacts.remove(who[0])
            return [bytes([OK])]
        if code == 31 and len(f) >= 2:                    # GET_CHANNEL (C-35, C-36)
            if f[1] >= MAX_CHANNELS:
                return err(E_NOT_FOUND)
            name, secret = self.channels[f[1]]
            field = bytearray(self.last_out[2:34].ljust(32, b"\0"))
            nb = name.encode()[:31] + b"\0"
            field[:len(nb)] = nb
            return [bytes([CHANNEL_INFO, f[1]]) + bytes(field) + secret]
        if code == 32 and 50 <= len(f) <= 65:             # SET_CHANNEL
            if f[1] >= MAX_CHANNELS:
                return err(E_NOT_FOUND)
            self.channels[f[1]] = (f[2:34].split(b"\0")[0].decode(errors="replace"), bytes(f[34:50]))
            self.stall_until = self.clock() + FLASH_PREFS
            return [bytes([OK])]
        if code == 10:                                    # SYNC_NEXT_MESSAGE (C-22)
            return [self.queue.pop(0)] if self.queue else [bytes([NO_MORE_MESSAGES])]
        if code == 3 and len(f) >= 7:                     # SEND_CHANNEL_TXT_MSG (C-38)
            if f[1] != TXT_PLAIN:
                return err(E_UNSUPPORTED)
            if f[2] >= MAX_CHANNELS:
                return err(E_NOT_FOUND)
            self.log.append(f"   channel {f[2]}: {self.name}: {f[7:].decode(errors='replace')}")
            self.echo(80)
            return [bytes([OK])]
        if code == 2 and len(f) >= 14:                    # SEND_TXT_MSG (C-39, C-40)
            if f[1] not in (TXT_PLAIN, TXT_CLI):
                return err(E_UNSUPPORTED)
            who = [c for c in self.contacts if c.key[:6] == f[7:13]]
            if not who:
                return err(E_NOT_FOUND)
            if len(f) - 13 > MAX_TEXT:
                return err(E_TABLE_FULL)
            self.log.append(f"   to {who[0].name}: {f[13:].decode(errors='replace')}")
            ack = self.next_ack
            self.next_ack += 1
            if self.rng.random() >= self.loss:
                trip = self.rng.uniform(0.5, 4.0) if self.busy else 0.5
                self.acks.append((self.clock() + trip, ack, int(trip * 1000)))
            self.echo(70)
            return [bytes([SENT, 1]) + struct.pack("<II", ack, 8000)]
        if code == 5:                                     # GET_DEVICE_TIME
            return [bytes([CURR_TIME]) + struct.pack("<I", self.now())]
        if code == 6 and len(f) >= 5:                     # SET_DEVICE_TIME (C-41)
            t = struct.unpack("<I", f[1:5])[0]
            if t < self.now():
                return err(E_ILLEGAL_ARG)
            self.base += t - self.now()
            return [bytes([OK])]
        if code == 7:                                     # SEND_SELF_ADVERT
            self.echo(110)
            return [bytes([OK])]
        if code == 8 and len(f) >= 2:                     # SET_ADVERT_NAME
            self.name = f[1:32].decode(errors="replace")
            self.stall_until = self.clock() + FLASH_PREFS
            return [bytes([OK])]
        if code == 11 and len(f) >= 11:                   # SET_RADIO_PARAMS
            freq, bw = struct.unpack("<II", f[1:9])
            if not (150000 <= freq <= 2500000 and 7000 <= bw <= 500000 and 5 <= f[9] <= 12 and 5 <= f[10] <= 8):
                return err(E_ILLEGAL_ARG)
            self.freq, self.bw, self.sf, self.cr = freq, bw, f[9], f[10]
            self.stall_until = self.clock() + FLASH_PREFS
            return [bytes([OK])]
        if code == 12 and len(f) >= 2:                    # SET_RADIO_TX_POWER
            p = struct.unpack("b", f[1:2])[0]
            if p < -9 or p > MAX_TX_POWER:
                return err(E_ILLEGAL_ARG)
            self.tx_power = p
            self.stall_until = self.clock() + FLASH_PREFS
            return [bytes([OK])]
        if code == 20:                                    # GET_BATT_AND_STORAGE (C-45)
            return [bytes([BATT_AND_STORAGE]) + struct.pack("<HII", 0, 48, 1408)]
        if code == 19 and f[1:] == b"reboot":             # REBOOT (C-43): no reply
            self.boot()
            return []
        if code == 51 and f[1:] == b"reset":              # FACTORY_RESET (C-43): no reply
            self.boot(wipe=True)
            return []
        return err(E_UNSUPPORTED)                         # C-11

    def echo(self, size):
        """Repeaters retransmit our own flood: heard as 0x88 only (C-26)."""
        if self.busy:
            for _ in range(self.rng.randint(1, 3)):
                self.echoes.append((self.clock() + self.rng.uniform(0.8, 3.0), self.raw_packet(size)))

    def tick(self) -> list:
        """The receive side of one loop pass: pushes due now."""
        out = []
        t = self.clock()
        for a in [a for a in self.acks if a[0] <= t]:
            self.acks.remove(a)
            out.append(bytes([PUSH_SEND_CONFIRMED]) + struct.pack("<II", a[1], a[2]))
        for e in [e for e in self.echoes if e[0] <= t]:
            self.echoes.remove(e)
            out += self.raw_report(e[1])
        while self.next_packet <= t:
            self.next_packet += self._gap(self.busy)
            if self.rng.random() < 0.2:
                out += self.advert()
            else:
                out += self.raw_report(self.raw_packet(self.rng.randint(12, 184)))
        while self.next_chat <= t:
            self.next_chat += self._gap(self.chatter)
            who = self.rng.choice(NAMES[:10])
            out += self.heard_message(self.channel_msg(0, f"{who}: {self.rng.choice(CHATTER)}", self.now()), 90)
        if self.started is not None:
            while self.script and self.started + self.script[0][0] <= t:
                _, kind, where, sender, text = self.script.pop(0)
                if kind == "chan":
                    fr = self.channel_msg(where, f"{sender}: {text}", self.now())
                else:
                    fr = self.contact_msg(self.contacts[where], text, self.now())
                out += self.heard_message(fr, 90) if self.busy else self.enqueue(fr)
        if self.contacts_dirty and self.contacts_dirty <= t:
            self.contacts_dirty = None
            self.stall_until = t + FLASH_CONTACTS
        return out

    def next_contact(self) -> list:
        """One step of a contact sync, when no command came this pass (C-33)."""
        if self.sync is None:
            return []
        if self.sync:
            c = self.sync.pop(0)
            self.sync_newest = max(self.sync_newest, c.lastmod)
            return [self.contact(c)]
        self.sync = None
        return [bytes([END_OF_CONTACTS]) + struct.pack("<I", self.sync_newest)]   # C-32


class Reader:
    """The firmware's own frame reader (ArduinoSerialInterface.cpp, C-02..C-05):
    wait for '<', take the next two bytes as the length whatever they are,
    then read that many bytes, keeping the first 176. No timeout: a torn
    frame waits for ever and swallows what comes next (C-04)."""

    def __init__(self):
        self.state, self.need, self.buf = 0, 0, bytearray()
        self.len_lo = 0

    def feed(self, data: bytes) -> list:
        frames = []
        for c in data:
            if self.state == 0:
                if c == 0x3C:                             # '<'
                    self.state = 1
            elif self.state == 1:
                self.len_lo, self.state = c, 2
            elif self.state == 2:
                self.need = self.len_lo | c << 8
                self.buf = bytearray()
                self.state = 3 if self.need else 0
            else:
                if len(self.buf) < MAX_FRAME:
                    self.buf.append(c)
                self.need -= 1
                if self.need == 0:
                    frames.append(bytes(self.buf))
                    self.state = 0
        return frames


def wire(frame: bytes) -> bytes:
    return b">" + struct.pack("<H", len(frame)) + frame


class FdTransport:
    def __init__(self, rfd: int, wfd: int):
        self.rfd, self.wfd = rfd, wfd
        os.set_blocking(rfd, False)

    def read(self, timeout: float) -> bytes:
        if not select.select([self.rfd], [], [], timeout)[0]:
            return b""
        try:
            return os.read(self.rfd, 4096)
        except BlockingIOError:
            return b""

    def write(self, data: bytes) -> None:
        view = memoryview(data)
        while view:
            try:
                view = view[os.write(self.wfd, view):]
            except BlockingIOError:
                select.select([], [self.wfd], [], 0.1)


def fifo_transport(fifo_in: str, fifo_out: str) -> FdTransport:
    """Hatari reads fifo_in and writes fifo_out. Opening both read-write
    means neither side blocks waiting for the other."""
    for f in (fifo_in, fifo_out):
        if not os.path.exists(f):
            os.mkfifo(f)
    wfd = os.open(fifo_in, os.O_RDWR)
    rfd = os.open(fifo_out, os.O_RDWR)
    return FdTransport(rfd, wfd)


def pty_transport() -> FdTransport:
    import pty
    import tty
    master, slave = pty.openpty()
    tty.setraw(slave)
    print(f"companionsim: pty {os.ttyname(slave)}", file=sys.stderr, flush=True)
    return FdTransport(master, master)


def serial_transport(dev: str, baud: int) -> FdTransport:
    import termios
    import tty
    fd = os.open(dev, os.O_RDWR | os.O_NOCTTY)
    tty.setraw(fd)
    a = termios.tcgetattr(fd)
    speed = getattr(termios, f"B{baud}")
    a[4] = a[5] = speed
    a[2] = (a[2] & ~(termios.CSTOPB | termios.PARENB | termios.CRTSCTS)) | termios.CLOCAL | termios.CREAD
    termios.tcsetattr(fd, termios.TCSANOW, a)
    return FdTransport(fd, fd)


def run(radio: Radio, t, duration: float, baud: int = 115200, power_on_after: float = 0,
        reboot_after: float = 0, time_scale: float = 1.0) -> None:
    """The firmware's main loop: each pass first the receive side (pushes),
    then at most one command (C-06), else one step of a contact sync.
    Bytes go out at the line rate (baud/10 a second); a flash write stalls
    the whole loop (C-48); bytes that arrive during start-up are lost (C-10).
    power_on_after: the radio is off (silent, deaf) for that many seconds first.
    reboot_after: the radio resets once, that many seconds after power-on.
    time_scale: the line runs as much faster as the radio's clock does.
    The firmware's writes block once the UART's 128-byte FIFO is full, so
    its loop (pushes, contacts) waits for the line: so does this one."""
    t0 = time.time()
    while power_on_after and time.time() - t0 < power_on_after:
        t.read(0.05)                                      # off: input goes nowhere
    if power_on_after:
        radio.boot()
    reboot_at = time.time() + reboot_after if reboot_after else None
    reader = Reader()
    end = time.time() + duration if duration else None
    shown, reports_shown = 0, 0
    pending, out, sent = [], bytearray(), 0.0
    rate = baud / 10.0 * time_scale
    last = time.time()
    while end is None or time.time() < end:
        busy = pending or radio.sync is not None or out
        data = t.read(0.002 if busy else 0.02)
        now = time.time()
        if reboot_at and now >= reboot_at:
            reboot_at = None
            radio.log.append("   reset (power dip)")
            radio.boot()
            reader = Reader()
            pending = []
        if radio.boot_text:
            radio.boot_text = False
            out += BOOT_TEXT
        if not radio.ready():
            data = b""
        elif len(out) > 128:                              # writes block: the loop waits
            pending += reader.feed(data)
        elif radio.clock() >= radio.stall_until:
            pending += reader.feed(data)
            frames = radio.tick()
            if pending:
                frames += radio.handle(pending.pop(0))
            else:
                frames += radio.next_contact()
            for f in frames:
                if len(f) > MAX_FRAME:                    # C-07
                    continue
                if f[0] != PUSH_LOG_RX_DATA:
                    radio.log.append("-> " + RESP.get(f[0], f"code {f[0]}"))
                radio.last_out = f
                out += wire(f)
        else:
            pending += reader.feed(data)
        sent += (now - last) * rate
        last = now
        n = min(len(out), int(sent))
        if n:
            t.write(bytes(out[:n]))
            del out[:n]
            sent -= n
        if not out:
            sent = min(sent, 64)
        for line in radio.log[shown:]:
            print(f"{time.strftime('%H:%M:%S')} companionsim: {line}", file=sys.stderr, flush=True)
        shown = len(radio.log)
        if radio.rx_reports - reports_shown >= 20:
            print(f"{time.strftime('%H:%M:%S')} companionsim: -> LOG_RX_DATA x{radio.rx_reports - reports_shown}",
                  file=sys.stderr, flush=True)
            reports_shown = radio.rx_reports


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--fifo-in", help="FIFO the emulator reads (its serial input)")
    ap.add_argument("--fifo-out", help="FIFO the emulator writes (its serial output)")
    ap.add_argument("--pty", action="store_true", help="open a pty and print its name")
    ap.add_argument("--serial", help="a serial device, e.g. /dev/ttyAMA0")
    ap.add_argument("--baud", type=int, default=115200, help="line rate for pacing (and --serial)")
    ap.add_argument("--name", default="Stand-in radio", help="the node's name")
    ap.add_argument("--busy", type=float, default=30, help="packets heard a minute (0 = quiet)")
    ap.add_argument("--chatter", type=float, default=2, help="random channel messages a minute")
    ap.add_argument("--loss", type=float, default=0.1, help="share of direct sends never confirmed")
    ap.add_argument("--contacts", type=int, default=12, help="contacts stored (up to 350)")
    ap.add_argument("--booted", action="store_true",
                    help="the radio was on before the client: no boot text, answers at once")
    ap.add_argument("--power-on-after", type=float, default=0, help="stay off this many seconds first")
    ap.add_argument("--reboot-after", type=float, default=0, help="reset once, this many seconds after power-on")
    ap.add_argument("--time-scale", type=float, default=1.0,
                    help="the radio's clock runs this many times faster (for Hatari's fast-forward)")
    ap.add_argument("--quiet", action="store_true", help="the old quiet mesh: no reports, no chatter, no loss")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--duration", type=float, default=0, help="stop after this many seconds")
    a = ap.parse_args()
    if a.quiet:
        a.busy = a.chatter = a.loss = 0
    if a.pty:
        t = pty_transport()
    elif a.serial:
        t = serial_transport(a.serial, a.baud)
    elif a.fifo_in and a.fifo_out:
        t = fifo_transport(a.fifo_in, a.fifo_out)
    else:
        ap.error("give --fifo-in and --fifo-out, --pty or --serial")
    t0 = time.time()
    clock = (lambda: t0 + (time.time() - t0) * a.time_scale) if a.time_scale != 1.0 else time.time
    radio = Radio(name=a.name, clock=clock, busy=a.busy, chatter=a.chatter, loss=a.loss,
                  contacts=min(a.contacts, MAX_CONTACTS), seed=a.seed, booted=a.booted)
    run(radio, t, a.duration, a.baud, a.power_on_after, a.reboot_after, a.time_scale)
    return 0


if __name__ == "__main__":
    sys.exit(main())
