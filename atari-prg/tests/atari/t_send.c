/* Sending under Hatari against utils/sim/companionsim.py on Modem 1: a
 * channel line must come back [sent] (OK) and a direct line [delivered]
 * (SENT, then SEND_CONFIRMED with its ack code); t_send.check reads what
 * the stand-in received, UTF-8 included. */
#include "chat.h"
#include "rt.h"
#include "serial.h"
#include "testlib.h"
#include "win.h"

static win_model m;
static chat_t c;

static long hz200(void) { return *(volatile long *)0x4ba; }
static long now(void) { return Supexec(hz200); }
static void send(const unsigned char *b, int n) { serial_write(b, n); }

static void pump(void)
{
    unsigned char buf[128];
    int n = serial_read(buf, sizeof buf);
    if (n) chat_feed(&c, buf, n, (unsigned long)now(), "13:40");
    else Vsync();
    chat_poll(&c, (unsigned long)now());
}

/* Does window w's newest message line end in mark? */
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

int main(void)
{
    long t0;
    int pub, anna;

    t_open();
    t_check(serial_open_port(SERIAL_MODEM1) == 0);
    win_init(&m);
    chat_init(&c, &m, send, (unsigned long)now());
    t0 = now();
    while (now() - t0 < 6000 && c.phase != CH_READY) pump();
    t_check(c.phase == CH_READY);
    t_check(chat_time(&c, (unsigned long)now()) > 1700000000UL);   /* the stand-in's clock */

    pub = win_find(&m, W_CHANNEL, 0);
    anna = win_open(&m, W_DIRECT, 0, "Anna");   /* contact 0 */
    t_check(pub == 1 && anna > 0);
    t_check(chat_send(&c, pub, "hej p\x86 alla", (unsigned long)now(), "13:40") == 0);
    t_check(chat_send(&c, anna, "hi Anna", (unsigned long)now(), "13:40") == 0);
    t_check(marked(pub, "[...]") && marked(anna, "[...]"));

    t0 = now();
    while (now() - t0 < 6000 && !(marked(pub, "[sent]") && c.delivered == 1)) pump();
    t_puts("200 Hz ticks to delivered: ");
    t_dec(now() - t0);
    t_puts("\r\n");
    t_check(marked(pub, "[sent]"));
    t_check(marked(anna, "[delivered]"));
    t_check(c.delivered == 1);

    serial_close();
    return t_done();
}
