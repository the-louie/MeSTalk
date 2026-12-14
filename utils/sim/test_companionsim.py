import hashlib
"""companionsim.py: answers as stock MeshCore a366955c's companion does."""
import os
import struct
import threading
import unittest

import companionsim as cs


class Clock:
    def __init__(self):
        self.t = 1765400000.0

    def __call__(self):
        return self.t


def frame(*parts) -> bytes:
    return b"".join(bytes([p]) if isinstance(p, int) else p for p in parts)


class TestRadio(unittest.TestCase):
    def setUp(self):
        self.clock = Clock()
        self.r = cs.Radio(clock=self.clock)

    def one(self, f):
        out = self.r.handle(f)
        self.assertEqual(len(out), 1, out)
        return out[0]

    def test_device_query_sets_version(self):
        f = self.one(frame(22, 3))
        self.assertEqual(f[0], cs.DEVICE_INFO)
        self.assertEqual(f[1], 13)
        self.assertEqual(len(f), 82)            # 4 + PIN 4 + 12 + 40 + 20 + 2
        self.assertEqual(f[60:80].rstrip(b"\0"), b"v1.19.0-sim")
        self.assertEqual(self.r.ver, 3)

    def test_app_start(self):
        f = self.one(frame(1, bytes(7), b"MeSTalk"))
        self.assertEqual(f[0], cs.SELF_INFO)
        self.assertEqual(f[4:36], self.r.key)
        self.assertEqual(struct.unpack("<II", f[48:56]), (869525, 62500))
        self.assertEqual((f[56], f[57]), (8, 8))
        self.assertEqual(f[58:], b"Stand-in radio")
        self.assertEqual(self.r.handle(frame(1, bytes(3))), [bytes([cs.ERR, cs.E_UNSUPPORTED])])  # C-11

    def sync(self, f):
        out = self.r.handle(f)
        while self.r.sync is not None:            # one contact per loop pass (C-33)
            out += self.r.next_contact()
        return out

    def test_flood_scope(self):
        key = hashlib.sha256(b"#se-jkp").digest()[:16]
        self.assertEqual(self.one(frame(64)), bytes([28]))                  # none yet
        self.assertEqual(self.one(frame(63, b"se-jkp".ljust(31, b"\0"), key))[0], 0)
        self.assertEqual(self.one(frame(64)), bytes([28]) + b"se-jkp".ljust(31, b"\0") + key)
        self.assertEqual(self.one(frame(54, 0, key))[0], 0)                 # this session
        self.assertEqual(self.r.scope_key, key)
        self.assertEqual(self.one(frame(54, 0))[0], 0)                      # back to the default
        self.assertIsNone(self.r.scope_key)
        self.assertEqual(self.one(frame(63))[0], 0)                         # cleared
        self.assertEqual(self.one(frame(64)), bytes([28]))

    def test_contacts(self):
        out = self.sync(frame(4))
        self.assertEqual([f[0] for f in out], [2, 3, 3, 3, 4])
        self.assertEqual(struct.unpack("<I", out[0][1:5])[0], 3)
        self.assertTrue(all(len(f) == 148 for f in out[1:4]))
        self.assertEqual(out[1][100:132].rstrip(b"\0"), b"Anna")
        self.assertEqual(struct.unpack("<I", out[4][1:5])[0], 1765400200)
        out = self.sync(frame(4, struct.pack("<I", 1765400100)))
        self.assertEqual([f[0] for f in out], [2, 3, 4])     # only the newer one
        self.assertEqual(struct.unpack("<I", out[0][1:5])[0], 3)   # but the total count (C-31)
        out = self.sync(frame(4, struct.pack("<I", 1800000000)))
        self.assertEqual(out[-1], bytes([4, 0, 0, 0, 0]))   # none newer: 0 (C-32)

    def test_contacts_sync_is_one_at_a_time(self):
        self.r.handle(frame(4))
        self.assertEqual(self.r.handle(frame(4)), [bytes([cs.ERR, cs.E_BAD_STATE])])   # C-34
        self.r.handle(frame(1, bytes(7), b"X"))             # APP_START aborts it (C-15)
        self.assertEqual(self.r.next_contact(), [])

    def test_many_contacts(self):
        r = cs.Radio(clock=self.clock, contacts=350)
        out = r.handle(frame(4))
        while r.sync is not None:
            out += r.next_contact()
        self.assertEqual(len(out), 352)
        self.assertEqual(len(set(f[1:33] for f in out[1:-1])), 350)

    def test_channels(self):
        f = self.one(frame(31, 1))
        self.assertEqual((f[0], f[1], len(f)), (cs.CHANNEL_INFO, 1, 50))
        self.assertEqual(f[2:34].rstrip(b"\0"), b"Jkpg")
        self.r.last_out = f                        # what run() last sent
        f = self.one(frame(31, 2))                 # empty slot: no error (C-35)
        self.assertEqual((f[0], f[2], f[34:50]), (cs.CHANNEL_INFO, 0, bytes(16)))
        self.assertNotEqual(f[3:7], bytes(4))      # leftover bytes after the NUL (C-36)
        self.assertEqual(self.one(frame(31, 40)), bytes([cs.ERR, cs.E_NOT_FOUND]))

    def test_script_and_sync(self):
        self.r.handle(frame(22, 3))
        self.r.handle(frame(1, bytes(7), b"X"))
        self.assertEqual(self.r.tick(), [])
        self.clock.t += 2.0
        self.assertEqual(self.r.tick(), [bytes([0x83]), bytes([0x83])])
        f = self.one(frame(10))
        self.assertEqual((f[0], f[2], f[3], f[4]), (cs.CHANNEL_MSG_RECV_V3, 0, 0, 0))
        self.assertEqual(f[11:], "Kalle: hej allihop".encode())
        f = self.one(frame(10))
        self.assertEqual(f[0], cs.CONTACT_MSG_RECV_V3)
        self.assertEqual(f[4:10], self.r.contacts[0].key[:6])
        self.assertEqual(f[16:], b"hello from Anna")
        self.assertEqual(self.one(frame(10)), bytes([cs.NO_MORE_MESSAGES]))

    def test_old_version_gets_old_frames(self):
        self.r.handle(frame(1, bytes(7), b"X"))      # no DEVICE_QUERY: version 0
        self.clock.t += 1.0
        self.r.tick()
        f = self.one(frame(10))
        self.assertEqual(f[0], cs.CHANNEL_MSG_RECV)
        self.assertEqual(f[8:], "Kalle: hej allihop".encode())

    def test_send_channel(self):
        self.assertEqual(self.one(frame(3, 0, 1, struct.pack("<I", 5), b"hej")), bytes([cs.OK]))
        self.assertEqual(self.one(frame(3, 0, 9, struct.pack("<I", 5), b"x")), bytes([cs.OK]))  # C-38
        self.assertEqual(self.one(frame(3, 0, 40, struct.pack("<I", 5), b"x")),
                         bytes([cs.ERR, cs.E_NOT_FOUND]))
        self.assertIn("   channel 1: Stand-in radio: hej", self.r.log)

    def test_send_direct_then_confirmed(self):
        pre = self.r.contacts[1].key[:6]
        f = self.one(frame(2, 0, 0, struct.pack("<I", 5), pre, b"hi"))
        self.assertEqual(f[0], cs.SENT)
        ack = f[2:6]
        self.assertEqual(self.r.tick(), [])
        self.clock.t += 0.6
        self.assertEqual(self.r.tick(), [bytes([0x82]) + ack + struct.pack("<I", 500)])
        self.assertEqual(self.one(frame(2, 0, 0, struct.pack("<I", 5), bytes(6), b"x")),
                         bytes([cs.ERR, cs.E_NOT_FOUND]))

    def test_settings(self):
        self.assertEqual(self.one(frame(8, b"Mega STE")), bytes([cs.OK]))
        self.assertEqual(self.one(frame(11, struct.pack("<II", 868000, 250000), 11, 5)), bytes([cs.OK]))
        self.assertEqual(self.one(frame(12, 10)), bytes([cs.OK]))
        self.assertEqual(self.one(frame(12, 30)), bytes([cs.ERR, cs.E_ILLEGAL_ARG]))
        self.assertEqual(self.one(frame(7, 1)), bytes([cs.OK]))
        f = self.one(frame(1, bytes(7), b"X"))
        self.assertEqual(f[2], 10)
        self.assertEqual(struct.unpack("<II", f[48:56]), (868000, 250000))
        self.assertEqual(f[58:], b"Mega STE")

    def test_time(self):
        f = self.one(frame(5))                    # newest contact + 1 at boot (C-42)
        self.assertEqual(f, bytes([cs.CURR_TIME]) + struct.pack("<I", 1765400201))
        self.assertEqual(self.one(frame(6, struct.pack("<I", 1800000000))), bytes([cs.OK]))
        f = self.one(frame(5))
        self.assertEqual(f, bytes([cs.CURR_TIME]) + struct.pack("<I", 1800000000))
        self.assertEqual(self.one(frame(6, struct.pack("<I", 1700000000))),
                         bytes([cs.ERR, cs.E_ILLEGAL_ARG]))       # never backwards (C-41)

    def test_short_device_query(self):
        self.assertEqual(self.one(frame(22)), bytes([cs.ERR, cs.E_UNSUPPORTED]))   # C-12

    def test_queue_holds_16(self):
        for i in range(20):
            self.r.enqueue(self.r.channel_msg(0, f"m{i}", 0))
        self.assertEqual(len(self.r.queue), 16)                    # C-20
        self.assertTrue(self.r.queue[0].endswith(b"m4"))          # oldest channel ones dropped (C-21)

    def test_reboot(self):
        self.r.handle(frame(22, 3))
        self.r.enqueue(b"\x11x")
        self.assertEqual(self.r.handle(frame(19, b"reboot")), [])  # no reply (C-43)
        self.assertEqual((self.r.ver, self.r.queue, self.r.boot_text), (0, [], True))
        self.assertFalse(self.r.ready())                           # C-10

    def test_busy_mesh(self):
        r = cs.Radio(clock=self.clock, busy=120, chatter=6)
        out = []
        for _ in range(600):                      # 60 s
            self.clock.t += 0.1
            out += r.tick()
        codes = [f[0] for f in out]
        self.assertGreater(codes.count(0x88), 90)                  # C-25
        self.assertGreater(codes.count(0x80), 5)                   # C-27
        self.assertGreater(codes.count(0x83), 1)                   # C-08: before any hello
        self.assertTrue(all(len(f) <= cs.MAX_FRAME for f in out))

    def test_unknown_command(self):
        self.assertEqual(self.one(frame(56, 0)), bytes([cs.ERR, cs.E_UNSUPPORTED]))


class TestWire(unittest.TestCase):
    def test_reader(self):
        r = cs.Reader()
        data = b"xx>" + b"<\x02\x00\x16\x03" + b"<\x00\x00" + b"<\x01\x00\x0a"
        out = []
        for i in range(len(data)):                 # one byte at a time
            out += r.feed(data[i:i + 1])
        self.assertEqual(out, [b"\x16\x03", b"\x0a"])
        # Oversize: read all of it, keep 176 (C-05); it swallows what follows (C-04)
        out = r.feed(b"<\xb1\x00" + bytes(170) + b"<\x01\x00\x0a")
        self.assertEqual(out, [])
        out = r.feed(bytes(3))
        self.assertEqual(len(out[0]), 176)

    def test_wire(self):
        self.assertEqual(cs.wire(b"\x00"), b">\x01\x00\x00")

    def test_run_over_pipes(self):
        a_r, s_w = os.pipe()                       # sim -> client
        s_r, a_w = os.pipe()                       # client -> sim
        os.write(a_w, b"<\x02\x00\x16\x03")        # during start-up: lost (C-10)
        threading.Timer(cs.BOOT_SECONDS + 0.2, os.write, (a_w, b"<\x02\x00\x16\x03")).start()
        cs.run(cs.Radio(), cs.FdTransport(s_r, s_w), cs.BOOT_SECONDS + 0.5)
        got = os.read(a_r, 4096)
        self.assertTrue(got.startswith(cs.BOOT_TEXT))             # C-09
        rest = got[len(cs.BOOT_TEXT):]
        self.assertEqual(rest[:4], b">\x52\x00\x0d")   # one 82-byte DEVICE_INFO
        self.assertEqual(len(rest), 85)


if __name__ == "__main__":
    unittest.main()
