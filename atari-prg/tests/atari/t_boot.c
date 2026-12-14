/* A radio that is not ready when MeSTalk starts. The stand-in sits on
 * Modem 2 only, is switched on 3 s (wall clock) after Hatari starts, prints
 * its boot text and is deaf for 1.5 s, then resets once 6 s later (Hatari runs about 30 times faster than the wall clock). The
 * program must keep asking on both ports until the radio answers on Modem 2
 * (as main.c does with chat_lost and port_find), reach READY, then see the
 * reset by its boot text and reach READY again. */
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

int main(void)
{
    unsigned char buf[128];
    long baud, t0;
    int port, answered, hunts = 0, ready_once = 0;

    t_open();
    port_fast = 57600L;                       /* Hatari: see port.h */
    port = port_find(0, &baud, &answered);
    t_check(!answered);                       /* nothing is on yet */

    win_init(&m);
    c.link = port_name(port, baud);
    chat_init(&c, &m, send, (unsigned long)now());
    t0 = now();
    while (now() - t0 < 230000L && !(ready_once && c.restarts == 1 && c.phase == CH_READY)) {
        int n = serial_read(buf, sizeof buf);
        if (n) chat_feed(&c, buf, n, (unsigned long)now(), "14:00");
        else Vsync();
        chat_poll(&c, (unsigned long)now());
        if (!answered && chat_lost(&c)) {     /* main.c's hunt */
            serial_close();
            port = port_find(0, &baud, &answered);
            c.link = port_name(port, baud);
            chat_init(&c, &m, send, (unsigned long)now());
            hunts++;
        }
        if (c.phase == CH_READY && !ready_once) {
            ready_once = 1;
            t_puts("READY after 200 Hz ticks: ");
            t_dec(now() - t0);
            t_puts(", hunts: ");
            t_dec(hunts);
            t_puts("\r\n");
        }
    }
    t_puts("restarts: ");
    t_dec(c.restarts);
    t_puts("\r\n");
    t_check(ready_once && port == 2 && hunts >= 1);
    t_check(c.restarts == 1 && c.phase == CH_READY && c.nchan == 2);
    t_check(c.dev.fw_ver == 13);              /* asked again after the reset */
    serial_close();
    return t_done();
}
