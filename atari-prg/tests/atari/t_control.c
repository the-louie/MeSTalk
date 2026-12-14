/* F1 under Hatari against utils/sim/companionsim.py on Modem 1: /name,
 * /radio and /power change the stand-in's settings, and F1's panel shows
 * the new values once they are read back. t_control.check reads the
 * stand-in's log. */
#include "chat.h"
#include "con.h"
#include "dump.h"
#include "rt.h"
#include "serial.h"
#include "testlib.h"
#include "win.h"

static win_model m;
static win_grid g;
static chat_t c;

static long hz200(void) { return *(volatile long *)0x4ba; }
static long now(void) { return Supexec(hz200); }
static void send(const unsigned char *b, int n) { serial_write(b, n); }

static void pump(void)
{
    unsigned char buf[128];
    int n = serial_read(buf, sizeof buf);
    if (n) chat_feed(&c, buf, n, (unsigned long)now(), "13:50");
    else Vsync();
    chat_poll(&c, (unsigned long)now());
}

static int streq(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

int main(void)
{
    long t0;

    t_open();
    t_check(con_init() == 0);
    t_check(serial_open_port(SERIAL_MODEM1) == 0);
    win_init(&m);
    c.link = "Modem 1, 19200 baud";
    chat_init(&c, &m, send, (unsigned long)now());
    t0 = now();
    while (now() - t0 < 6000 && c.phase != CH_READY) pump();
    t_check(c.phase == CH_READY);
    t_check(streq(m.panel[0], "Link: Modem 1, 19200 baud, connected"));
    t_check(streq(m.panel[3], "Settings: 869.525 MHz, bandwidth 62.5 kHz, SF8, CR8, 22 dBm"));

    t_check(chat_command(&c, "/name Mega STE", (unsigned long)now(), "12:00") == 0);
    t_check(chat_command(&c, "/radio 868 250 11 5", (unsigned long)now(), "12:00") == 0);
    t_check(chat_command(&c, "/power 10", (unsigned long)now(), "12:00") == 0);
    t0 = now();
    while (now() - t0 < 6000 && !streq(m.panel[3], "Settings: 868 MHz, bandwidth 250 kHz, SF11, CR5, 10 dBm"))
        pump();
    t_puts("200 Hz ticks to the new settings: ");
    t_dec(now() - t0);
    t_puts("\r\n");
    t_check(streq(m.panel[3], "Settings: 868 MHz, bandwidth 250 kHz, SF11, CR5, 10 dBm"));
    t_check(m.panel[2][0] && !memcmp(m.panel[2], "Node: Mega STE, key ", 20));
    t_check(chat_limit(&c, win_find(&m, W_CHANNEL, 0)) == 160 - 10);   /* "Mega STE: " */

    win_show(&m, 0);
    win_render(&m, "13:50", &g);
    con_draw(&g);
    t_check(dump_screen("C:\\SCREEN.BIN") == 0);

    serial_close();
    con_exit();
    return t_done();
}
