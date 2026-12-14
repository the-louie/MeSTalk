#!/usr/bin/env python3
"""Host side of t_serial: on each port's FIFO pair, wait for "HELO" from the
Atari, answer "PING", then expect "PONG". Logs one line per port."""
import os, select, sys, time

def port(io, inp, out):
    for f in (inp, out):
        p = os.path.join(io, f)
        if not os.path.exists(p):
            os.mkfifo(p)
    # read-write opens: neither side blocks waiting for the other
    w = os.open(os.path.join(io, inp), os.O_RDWR)
    r = os.open(os.path.join(io, out), os.O_RDWR)
    return r, w

def expect(r, want, timeout=120):
    got = b""
    end = time.time() + timeout
    while want not in got and time.time() < end:
        if select.select([r], [], [], 0.5)[0]:
            got += os.read(r, 64)
    return want in got, got

def main():
    io = sys.argv[1]
    ports = [("modem1", *port(io, "rs232-in", "rs232-out")),
             ("modem2", *port(io, "scc-b-in", "scc-b-out"))]
    open(os.path.join(io, "ready"), "w").close()
    for name, r, w in ports:
        ok, got = expect(r, b"HELO")
        if not ok:
            print(f"{name}: no HELO, got {got!r}", flush=True)
            return 1
        os.write(w, b"PING")
        ok, got = expect(r, b"PONG")
        print(f"{name}: {'PONG' if ok else f'no PONG, got {got!r}'}", flush=True)
    return 0

sys.exit(main())
