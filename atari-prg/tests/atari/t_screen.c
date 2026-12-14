/* The windows on the real screen under Hatari, run in ST Low, Medium and
 * High (t_screen.res): canned chat, window switch with F3, unread marks,
 * scrollback, and every screen cell compared with the rendered grid. */
#include "con.h"
#include "dump.h"
#include "rt.h"
#include "testlib.h"
#include "win.h"

static win_model m;
static win_grid g;

static long hz200(void) { return *(volatile long *)0x4ba; }
static long now(void) { return Supexec(hz200); }

/* Cells on screen that differ from the grid */
static int mismatches(void)
{
    int r, c, bad = 0;
    for (r = 0; r < WIN_ROWS; r++)
        for (c = 0; c < WIN_COLS; c++)
            if (!con_peek(r, c, g.ch[r][c], g.at[r][c])) bad++;
    return bad;
}

static int grid_has(int row, const char *s)
{
    int c, i;
    for (c = 0; c < WIN_COLS; c++) {
        for (i = 0; s[i] && c + i < WIN_COLS && g.ch[row][c + i] == (unsigned char)s[i]; i++)
            ;
        if (!s[i]) return 1;
    }
    return 0;
}

/* Screen bytes of a blank cell, addressed here, not through con.c: in
 * High 16 rows of 80 bytes; in Medium 8 rows of 160, plane words
 * interleaved. */
static int blank_is(int row, int col, unsigned char p0, unsigned char p1)
{
    const unsigned char *s = (const unsigned char *)Logbase();
    int y;
    if (con_rez() == 2) {
        for (y = 0; y < 16; y++)
            if (s[(long)(row * 16 + y) * 80 + col] != p0) return 0;
    } else {
        for (y = 0; y < 8; y++) {
            const unsigned char *p = s + (long)(row * 8 + y) * 160 + (col >> 1) * 4 + (col & 1);
            if (p[0] != p0 || p[2] != p1) return 0;
        }
    }
    return 1;
}

static void show(void)
{
    win_render(&m, "12:34", &g);
    con_draw(&g);
}

int main(void)
{
    int i, pub, anna;
    long t0, full;
    char line[24];

    t_open();
    t_check(con_init() == 0);
    t_puts("resolution in use: ");
    t_dec(con_rez());
    t_puts("\r\n");
    t_check(con_rez() == 1 || con_rez() == 2);

    win_init(&m);
    win_print(&m, 0, A_HI, "MeSTalk - control window");
    pub = win_open(&m, W_CHANNEL, 0, "Public");
    anna = win_open(&m, W_DIRECT, 3, "Anna");
    win_msg(&m, pub, "12:30", "Kalle", "hej allihop");
    win_msg(&m, anna, "12:31", "Anna", "hello from Anna");

    t0 = now();
    show();
    full = now() - t0;
    t_puts("full draw, 200 Hz ticks: ");
    t_dec(full);
    t_puts("\r\n");
    t_check(mismatches() == 0);
    t_check(grid_has(0, "MeSTalk - control"));
    t_check(grid_has(23, "[Act: 2,3]"));
    if (con_rez() == 2) {
        t_check(blank_is(10, 70, 0x00, 0));   /* white paper */
        t_check(blank_is(0, 70, 0xff, 0));    /* bar: inverse */
    } else {
        t_check(blank_is(10, 70, 0x00, 0x00));   /* colour 0 */
        t_check(blank_is(0, 70, 0xff, 0x00));    /* bar: colour 1 */
    }

    win_key(&m, SC_F1 + 2, 0);                /* F3: Anna */
    show();
    t_check(m.cur == anna);
    t_check(mismatches() == 0);
    t_check(grid_has(0, "MeSTalk - Anna"));
    t_check(grid_has(22, "<Anna> hello from Anna"));
    t_check(grid_has(23, "[Act: 2]"));

    for (i = 0; i < 40; i++) {                /* scrollback */
        line[fmt_uint(line, (unsigned long)i, 2)] = 0;
        win_msg(&m, anna, "12:32", "Anna", line);
    }
    win_key(&m, SC_UP, 0);
    t0 = now();
    show();
    t_puts("scroll draw, 200 Hz ticks: ");
    t_dec(now() - t0);
    t_puts("\r\n");
    t_check(mismatches() == 0);
    t_check(grid_has(23, "-- more --"));
    t_check(grid_has(22, "<Anna> 28"));
    win_key(&m, SC_HOME, 0);
    win_key(&m, 0x23, 'h');                   /* typing */
    win_key(&m, 0x17, 'i');
    show();
    t_check(mismatches() == 0);
    t_check(grid_has(22, "<Anna> 39") && grid_has(24, "[Anna] hi"));
    win_key(&m, SC_F1, 0);                    /* F1 for the picture */
    show();
    t_check(dump_screen("C:\\SCREEN.BIN") == 0);   /* tools/scr2png.py makes a PNG */

    con_exit();
    return t_done();
}
