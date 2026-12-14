/* The serial layer, under Hatari: on Modem 1 (MFP) and
 * Modem 2 (SCC channel B) send "HELO", read "PING" from the host
 * (t_serial.py) and answer "PONG". The Atari speaks first: bytes sent
 * before the port is open are lost. */
#include "rt.h"
#include "serial.h"
#include "testlib.h"

static long hz200(void) { return *(volatile long *)0x4ba; }
static long now(void) { return Supexec(hz200); }

/* Collects n bytes into buf; returns how many came within 10 s. */
static int read_n(unsigned char *buf, int n)
{
    int got = 0;
    long t0 = now();
    while (got < n && now() - t0 < 2000) {
        int k = serial_read(buf + got, n - got);
        got += k;
        if (!k) Vsync();
    }
    return got;
}

static void ping(int port)
{
    unsigned char buf[4];
    t_check(serial_open_port(port) == 0);
    serial_write((const unsigned char *)"HELO", 4);
    t_check(read_n(buf, 4) == 4);
    t_check(memcmp(buf, "PING", 4) == 0);
    serial_write((const unsigned char *)"PONG", 4);
    /* Let the transmit buffer drain (4 bytes take 2 ms) before the port is
     * closed and the emulator shut down: without this the host never saw
     * Modem 2's "PONG". */
    for (int i = 0; i < 25; i++) Vsync();
    serial_close();
}

int main(void)
{
    t_open();
    ping(SERIAL_MODEM1);
    ping(SERIAL_MODEM2);
    return t_done();
}
