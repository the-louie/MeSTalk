/* port.c under Hatari: the stand-in radio only on Modem 2, so port_find()
 * must settle there at Modem 2's speed, the first port it asks; then a session
 * on it reaches READY. */
#include "chat.h"
#include "port.h"
#include "rt.h"
#include "serial.h"
#include "testlib.h"
#include "win.h"

static win_model m;
static chat_t c;

static long hz200(void) { return *(volatile long *)0x4ba; }
static long now(void) { return Supexec(hz200); }
static void send(const unsigned char *b, int n) { serial_write(b, n); }

static int streq(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

int main(void)
{
    unsigned char buf[128];
    long baud, t0;
    int port, answered;

    t_open();
    port_fast = 57600L;                       /* Hatari: see port.h */
    t0 = now();
    port = port_find(0, &baud, &answered);
    t_puts("found in 200 Hz ticks: ");
    t_dec(now() - t0);
    t_puts("\r\n");
    t_check(port == 2 && answered);
    t_check(baud == 57600L);
    t_check(streq(port_name(port, baud), "Modem 2, 57600 baud"));

    win_init(&m);
    c.link = port_name(port, baud);
    chat_init(&c, &m, send, (unsigned long)now());
    t0 = now();
    while (now() - t0 < 6000 && c.phase != CH_READY) {
        int n = serial_read(buf, sizeof buf);
        if (n) chat_feed(&c, buf, n, (unsigned long)now(), "14:00");
        else Vsync();
        chat_poll(&c, (unsigned long)now());
    }
    t_check(c.phase == CH_READY && c.nchan == 2);
    t_check(streq(m.panel[0], "Link: Modem 2, 57600 baud, connected"));
    serial_close();
    return t_done();
}
