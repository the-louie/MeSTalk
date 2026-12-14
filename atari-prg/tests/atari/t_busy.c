/* MeSTalk under a busy mesh: the stand-in on Modem 2 with 340
 * contacts, 120 packets heard and 6 channel messages a minute (its clock 10x
 * fast, to keep up with Hatari's fast-forward), and no direct send ever
 * confirmed. Every packet heard is a LOG_RX_DATA push of up to 176 bytes
 * between the answers; nodes the radio adds give ADVERT pushes with only a
 * key. The program must stay in step, fetch new nodes' names, mark the
 * unconfirmed send [failed], and never spend 0.5 s in one pass of its loop. */
#include "chat.h"
#include "con.h"
#include "dump.h"
#include "port.h"
#include "rt.h"
#include "serial.h"
#include "testlib.h"
#include "win.h"

static win_model m;
static win_grid g;
static chat_t c;
static long worst;

static long hz200(void) { return *(volatile long *)0x4ba; }
static long now(void) { return Supexec(hz200); }
static void send(const unsigned char *b, int n) { serial_write(b, n); }

static int has(int w, const char *s)
{
    int i, k, n = (int)strlen(s);
    for (i = 0; i < m.w[w].count; i++) {
        int idx = m.w[w].head - 1 - i;
        if (idx < 0) idx += WIN_LINES;
        for (k = 0; k + n <= WIN_COLS; k++)
            if (!memcmp(m.w[w].lines[idx].ch + k, s, n)) return 1;
    }
    return 0;
}

static int marked(int w, const char *mark)
{
    int i, n = (int)strlen(mark);
    for (i = 0; i < m.w[w].count && i < 3; i++) {
        int idx = m.w[w].head - 1 - i;
        if (idx < 0) idx += WIN_LINES;
        if (!memcmp(m.w[w].lines[idx].ch + WIN_COLS - n, mark, n)) return 1;
    }
    return 0;
}

/* One pass of main.c's loop, without the keyboard; the screen is drawn when
 * something changed, as main.c does. */
static void pump(void)
{
    unsigned char buf[128];
    long t = now();
    int n, dirty = 0;
    while ((n = serial_read(buf, sizeof buf)) > 0) dirty |= chat_feed(&c, buf, n, (unsigned long)now(), "14:10");
    dirty |= chat_poll(&c, (unsigned long)now());
    if (dirty) {
        win_render(&m, "14:10", &g);
        con_draw(&g);
    } else {
        Vsync();
    }
    t = now() - t;
    if (t > worst) worst = t;
}

int main(void)
{
    long baud, t0;
    int port, answered, anna, i, named = 0;

    t_open();
    t_check(con_init() == 0);
    port_fast = 57600L;                       /* Hatari: see port.h */
    port = port_find(2, &baud, &answered);
    t_check(port == 2 && answered);
    win_init(&m);
    c.link = port_name(port, baud);
    chat_init(&c, &m, send, (unsigned long)now());

    t0 = now();
    while (now() - t0 < 30000L && !(c.phase == CH_READY && win_find(&m, W_DIRECT, 0) > 0)) pump();
    t_puts("READY, contacts ");
    t_dec(c.ncontacts);
    t_puts(", 200 Hz ticks ");
    t_dec(now() - t0);
    t_puts("\r\n");
    t_check(c.phase == CH_READY && c.nchan == 2 && c.ncontacts >= 340);

    worst = 0;                                /* the first full draw does not count */
    anna = win_find(&m, W_DIRECT, 0);
    t_check(anna > 0 && chat_send(&c, anna, "hi Anna", (unsigned long)now(), "14:10") == 0);

    t0 = now();
    while (now() - t0 < 150000L && !(c.heard >= 300 && c.adverts >= 20 && named && marked(anna, "[failed]"))) {
        pump();
        for (named = 0, i = 340; i < c.ncontacts; i++)
            if (c.contacts[i].named && !memcmp(c.contacts[i].name, "Nod ", 4)) named++;
    }
    t_puts("heard ");
    t_dec((long)c.heard);
    t_puts(", adverts ");
    t_dec((long)c.adverts);
    t_puts(", new contacts named ");
    t_dec(named);
    t_puts(", received ");
    t_dec((long)c.received);
    t_puts(", worst pass in 200 Hz ticks ");
    t_dec(worst);
    t_puts("\r\nreader: frames ");
    t_dec((long)c.rd.frames);
    t_puts(", skipped ");
    t_dec((long)c.rd.skipped);
    t_puts(", oversize ");
    t_dec((long)c.rd.oversize);
    t_puts(", torn ");
    t_dec((long)c.rd.torn);
    t_puts("\r\n");
    t_check(c.heard >= 300 && c.adverts >= 20);
    t_check(named >= 1 && has(0, "New contact: Nod "));
    t_check(marked(anna, "[failed]"));
    t_check(c.received >= 6);                 /* chatter kept coming in */
    t_check(c.rd.skipped == 0 && c.rd.oversize == 0 && c.rd.torn == 0);
    t_check(worst < 100);                     /* 0.5 s */

    win_show(&m, 0);
    win_render(&m, "14:10", &g);
    con_draw(&g);
    t_check(dump_screen("C:\\SCREEN.BIN") == 0);
    serial_close();
    con_exit();
    return t_done();
}
