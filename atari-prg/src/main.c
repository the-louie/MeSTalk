/* MESTALK.PRG (MeSTalk): MeshCore chat for the Mega STE. The radio, found on
 * Modem 2 at 115200 or Modem 1 at 19200 (port.c), speaks MeshCore's
 * companion protocol (chat.c); messages land in their
 * windows (win.c, con.c). A typed line goes to the current window's
 * channel or contact; lines starting with / are commands (chat.c, F1);
 * /quit ends the program. */
#include "keys.h"
#include "settings.h"
#include "chat.h"
#include "con.h"
#include "port.h"
#include "rt.h"
#include "serial.h"
#include "tos.h"
#include "win.h"

static win_model m;
static win_grid g;
static chat_t c;

static long hz200(void) { return *(volatile long *)0x4ba; }
static unsigned long now(void) { return (unsigned long)Supexec(hz200); }
static void send(const unsigned char *b, int n) { serial_write(b, n); }

static void clock_now(char *hhmm)
{
    unsigned short t = Tgettime();
    fmt_uint(hhmm, t >> 11, 2);
    hhmm[2] = ':';
    fmt_uint(hhmm + 3, (t >> 5) & 63, 2);
    hhmm[5] = 0;
}

static settings_t set;           /* MESTALK.INF */
#define layout set.keys

/* "/keys [name]": -1 if not a /keys command */
static int is_keys(const char *s)
{
    if (s[0] != '/' || s[1] != 'k' || s[2] != 'e' || s[3] != 'y' || s[4] != 's') return -1;
    return s[5] == ' ' || !s[5] ? 0 : -1;
}

/* chat.c's set_clock: GEMDOS's clock and the hardware clock (the Mega
 * STE's real-time clock, through XBIOS), in DOS date and time words. */
static void set_clock(int y, int mo, int d, int h, int mi, int s)
{
    unsigned short date = (unsigned short)(((y - 1980) << 9) | (mo << 5) | d);
    unsigned short time = (unsigned short)((h << 11) | (mi << 5) | (s / 2));
    if (y < 1980 || y > 2107) return;
    Tsetdate(date);
    Tsettime(time);
    Settime(((unsigned long)date << 16) | time);
}

static void keys_command(const char *s)
{
    char line[100];
    int n = 0, l, i;
    const char *t;
    s += 5;
    while (*s == ' ') s++;
    l = *s ? keys_parse(s) : -2;
    if (l >= 0) {
        layout = l;
        t = "Keyboard: ";
        while (*t) line[n++] = *t++;
        for (t = keys_title(l); *t; ) line[n++] = *t++;
        for (t = settings_save(&set) ? ". Not saved: MESTALK.INF could not be written." : ", saved in MESTALK.INF."; *t; )
            line[n++] = *t++;
    } else {
        t = l == -2 ? "Keyboard: " : "No such layout. ";
        while (*t) line[n++] = *t++;
        if (l == -2) {
            for (t = keys_title(layout); *t; ) line[n++] = *t++;
            line[n++] = '.';
            line[n++] = ' ';
        }
        for (t = "/keys "; *t; ) line[n++] = *t++;
        for (i = 0; i < KEYS_N; i++) {
            if (i) line[n++] = '|';
            for (t = keys_name(i); *t; ) line[n++] = *t++;
        }
    }
    line[n] = 0;
    win_print(&m, m.cur, l == -1 ? A_HI : A_TEXT, line);
}

static int is_quit(const char *s)
{
    return s[0] == '/' && s[1] == 'q' && s[2] == 'u' && s[3] == 'i' && s[4] == 't' && !s[5];
}

/* "/port 1" or "/port 2": 1 or 2; 0 for "/port" alone (try both); -1 if
 * not a /port command */
static int is_port(const char *s)
{
    if (!memcmp(s, "/reconnect", 11)) return 0;   /* irssi's name */
    if (s[0] != '/' || s[1] != 'p' || s[2] != 'o' || s[3] != 'r' || s[4] != 't') return -1;
    if (!s[5]) return 0;
    if (s[5] == ' ' && (s[6] == '1' || s[6] == '2') && !s[7]) return s[6] - '0';
    return -1;
}

static int port;              /* open port, 0: none */
static int hunting;           /* no radio found yet: keep asking on both ports */

/* Finds the radio (force 0: try both) and starts a session there. */
static void connect(int force)
{
    long baud;
    int answered;
    if (port) serial_close();
    if (!hunting)
        win_print(&m, 0, A_TEXT, force == 1 ? "Asking for the radio on Modem 1..." :
                                 force == 2 ? "Asking for the radio on Modem 2..." :
                                              "Asking for the radio on Modem 2, then Modem 1...");
    port = port_find(force, &baud, &answered);
    if (!port) {
        win_print(&m, 0, A_HI, "That port is not available.");
        return;
    }
    c.link = port_name(port, baud);
    if (!answered && !hunting && force)
        win_print(&m, 0, A_HI, "No answer yet; still asking on the port shown in the panel.");
    if (!answered && !hunting && !force)
        win_print(&m, 0, A_HI, "No answer yet; still asking on both ports.");
    hunting = !answered && !force;
    chat_init(&c, &m, send, now());
}

int main(void)
{
    char hhmm[6], shown[6] = "";
    unsigned char buf[128];
    int dirty = 1;

    if (con_init()) {
        Cconws("MeSTalk needs ST Medium or ST High.\r\n");
        Crawcin();
        return 1;
    }
    settings_load(&set);
    c.set = &set;
    c.save = settings_save;
    c.set_clock = set_clock;
    win_init(&m);
    win_print(&m, 0, A_HI, "MeSTalk: MeshCore chat for the Atari ST");
    connect(0);

    for (;;) {
        int n;
        clock_now(hhmm);
        if (port) {
            while ((n = serial_read(buf, sizeof buf)) > 0) dirty |= chat_feed(&c, buf, n, now(), hhmm);
            dirty |= chat_poll(&c, now());
            if (hunting && chat_lost(&c)) {   /* a radio booting or plugged in late */
                connect(0);
                dirty = 1;
            }
        }
        if (memcmp(hhmm, shown, 6)) dirty = 1;
        if (Bconstat(2)) {
            long k = Bconin(2);
            unsigned char scan = (unsigned char)(k >> 16);
            int shift = (int)Kbshift(-1);
            int r;
            if ((shift & KS_CTRL) && scan >= SC_F1 && scan <= SC_F10) scan += SC_CTRL;   /* F11-F20 */
            r = win_key(&m, scan, keys_map(layout, scan, shift, (unsigned char)k));
            if (r == K_HELP) {
                win_modal(&m, "Help: MeSTalk keys and commands", chat_help, chat_help_n);
                dirty = 1;
            }
            if (r == K_ENTER) {
                m.input[m.len] = 0;
                if (is_quit(m.input)) break;
                if (is_keys(m.input) != -1) {
                    keys_command(m.input);
                    win_clear_input(&m);
                } else if (is_port(m.input) >= 0) {
                    hunting = 0;
                    connect(is_port(m.input));
                    win_clear_input(&m);
                } else if (m.input[0] == '/') {
                    if (port) chat_command(&c, m.input, now(), hhmm);
                    else win_print(&m, m.cur, A_HI, "No radio port; only /quit works.");
                    win_clear_input(&m);
                } else if (!port) {
                    win_print(&m, m.cur, A_HI, "No radio port.");
                } else if (chat_send(&c, m.cur, m.input, now(), hhmm) == 0) {
                    win_clear_input(&m);    /* sent; if refused, the reason shows and the line stays */
                }
            }
            if (r != K_NONE) dirty = 1;
        }
        m.max = (short)(port ? chat_limit(&c, m.cur) : WIN_INPUT);
        if (dirty) {
            win_render(&m, hhmm, &g);
            con_draw(&g);
            memcpy(shown, hhmm, 6);
            dirty = 0;
        } else {
            Vsync();
        }
    }
    if (port) serial_close();
    con_exit();
    return 0;
}
