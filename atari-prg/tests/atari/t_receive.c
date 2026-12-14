/* Receiving under Hatari: chat.c over Modem 1 against
 * utils/sim/companionsim.py, whose script sends two channel messages and
 * one direct message after APP_START. Each must land in its own window
 * with the sender, and the screen must show it. */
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

int main(void)
{
    unsigned char buf[128];
    long t0;
    int pub, jkpg, anna;

    t_open();
    t_check(con_init() == 0);
    t_check(serial_open_port(SERIAL_MODEM1) == 0);
    win_init(&m);
    chat_init(&c, &m, send, (unsigned long)now());

    t0 = now();
    while (now() - t0 < 30000 && !(c.received >= 3 && c.phase == CH_READY)) {
        int n = serial_read(buf, sizeof buf);
        if (n) chat_feed(&c, buf, n, (unsigned long)now(), "13:37");
        else Vsync();
        chat_poll(&c, (unsigned long)now());
    }
    t_puts("messages received: ");
    t_dec((long)c.received);
    t_puts(", 200 Hz ticks: ");
    t_dec(now() - t0);
    t_puts("\r\n");
    t_check(c.received == 3 && c.phase == CH_READY);
    t_check(c.nchan == 2 && c.ncontacts == 3);
    t_check(c.rd.skipped == 0 && c.rd.oversize == 0);

    pub = win_find(&m, W_CHANNEL, 0);
    jkpg = win_find(&m, W_CHANNEL, 1);
    anna = win_find(&m, W_DIRECT, 0);
    t_check(pub == 1 && jkpg == 2 && anna == 3);
    t_check(has(0, "Node Stand-in radio: 869.525 MHz, bandwidth 62.5 kHz, SF8, CR8, 22 dBm"));
    t_check(has(0, "2 channels, 3 contacts."));
    t_check(has(pub, "13:37 <Kalle> hej allihop"));
    t_check(has(jkpg, "13:37 <Bertil> test p\x86 kanal 2"));
    t_check(has(anna, "13:37 <Anna> hello from Anna"));
    t_check(m.w[pub].unread && m.w[jkpg].unread && m.w[anna].unread);

    win_show(&m, jkpg);                       /* the picture: F3 */
    win_render(&m, "13:37", &g);
    con_draw(&g);
    t_check(dump_screen("C:\\SCREEN.BIN") == 0);

    serial_close();
    con_exit();
    return t_done();
}
