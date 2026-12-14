/* win.c: windows, wrapping, scrollback, unread marks, the input line and
 * the rendered grid. */
#include <stdio.h>
#include <string.h>

#include "rt.c"
#include "win.c"
#include "check.h"

static win_model m;
static win_grid g;

/* Row r of the grid as a string, trailing spaces cut. */
static const char *row(int r)
{
    static char b[WIN_COLS + 1];
    int n = WIN_COLS;
    memcpy(b, g.ch[r], WIN_COLS);
    while (n > 0 && b[n - 1] == ' ') n--;
    b[n] = 0;
    return b;
}

static void type(const char *s)
{
    while (*s) win_key(&m, 0x10, (unsigned char)*s++);   /* any scancode */
}

static void test_open_and_show(void)
{
    int a, b, i;
    win_init(&m);
    a = win_open(&m, W_CHANNEL, 0, "Public");
    b = win_open(&m, W_DIRECT, 7, "Anna");
    CHECK(a == 1 && b == 2);
    CHECK(win_find(&m, W_DIRECT, 7) == 2 && win_find(&m, W_CHANNEL, 7) == -1);
    for (i = 3; i < WIN_MAX; i++) CHECK(win_open(&m, W_CHANNEL, (short)i, "x") == i);
    CHECK(win_open(&m, W_CHANNEL, 99, "full") == -1);

    win_render(&m, "12:34", &g);
    CHECK(strcmp(row(0), " MeSTalk - control") == 0);
    CHECK(strcmp(row(23), " [12:34] [F1 control]") == 0);
    CHECK(strcmp(row(24), "[control]") == 0);
    CHECK(g.at[0][5] == A_BAR && g.at[24][1] == A_HI);

    win_key(&m, SC_F1 + 2, 0);                /* F3 */
    CHECK(m.cur == 2);
    win_render(&m, "12:34", &g);
    CHECK(strcmp(row(0), " MeSTalk - Anna") == 0);
    win_key(&m, SC_F1 + 9, 0);                /* F10: window 9 */
    CHECK(m.cur == 9);
    win_key(&m, SC_CTRL + SC_F1 + 1, 0);      /* Ctrl+F2: F12, window 11 */
    CHECK(m.cur == 11);
    win_render(&m, "12:34", &g);
    CHECK(strcmp(row(23), " [12:34] [F12 x]") == 0);
    win_key(&m, SC_CTRL + SC_F10, 0);         /* Ctrl+F10: F20 */
    CHECK(m.cur == 19);
}

static void test_unread(void)
{
    win_init(&m);
    win_open(&m, W_CHANNEL, 0, "Public");
    win_open(&m, W_CHANNEL, 1, "Jkpg");
    win_msg(&m, 1, "12:00", "Kalle", "hej");
    win_msg(&m, 2, "12:01", "Bertil", "hallo");
    win_msg(&m, 0, "12:02", 0, "shown, so not unread");
    win_render(&m, "12:05", &g);
    CHECK(strcmp(row(23), " [12:05] [F1 control] [Act: 2,3]") == 0);
    CHECK(g.at[23][28] == A_BARHI && g.at[23][29] == A_BAR && g.at[23][30] == A_BARHI);
    win_show(&m, 2);
    win_render(&m, "12:05", &g);
    CHECK(strcmp(row(23), " [12:05] [F3 Jkpg] [Act: 2]") == 0);
    CHECK(strcmp(row(22), "12:01 <Bertil> hallo") == 0);
    CHECK(g.at[22][0] == A_DIM && g.at[22][7] == A_NICK && g.at[22][15] == A_TEXT);
    win_show(&m, 5);                          /* free: stays */
    CHECK(m.cur == 2);
}

static void test_wrap(void)
{
    static const char *word10 = "abcdefghi ";
    char text[200] = "";
    int i;
    win_init(&m);
    for (i = 0; i < 9; i++) strcat(text, word10);   /* 90 chars, words of 9 */
    win_msg(&m, 0, "12:00", "Anna", text);
    win_render(&m, "12:00", &g);
    /* "12:00 <Anna> " is 13 columns; 6 words fit in 80 (13 + 6*10 = 73,
     * a 7th ends at 82): the rest goes on an indented line */
    CHECK(strncmp(row(21), "12:00 <Anna> abcdefghi abcdefghi", 32) == 0);
    CHECK(strlen(row(21)) == 13 + 6 * 10 - 1);
    CHECK(strncmp(row(22), "             abcdefghi", 22) == 0);
    CHECK(m.w[0].count == 2);

    win_init(&m);                             /* one 100-char word: split */
    memset(text, 'x', 100);
    text[100] = 0;
    win_print(&m, 0, A_HI, text);
    win_render(&m, "12:00", &g);
    CHECK(strlen(row(21)) == 80 && strlen(row(22)) == 20);
    CHECK(g.at[22][0] == A_HI);
}

static void test_scroll(void)
{
    char b[16];
    int i;
    win_init(&m);
    for (i = 0; i < 150; i++) {               /* more than the 100 kept */
        sprintf(b, "line %d", i);
        win_print(&m, 0, A_TEXT, b);
    }
    CHECK(m.w[0].count == WIN_LINES);
    win_render(&m, "00:00", &g);
    CHECK(strcmp(row(22), "line 149") == 0 && strcmp(row(1), "line 128") == 0);

    win_key(&m, SC_UP, 0);                    /* half a page back */
    win_render(&m, "00:00", &g);
    CHECK(strcmp(row(22), "line 138") == 0);
    CHECK(strstr(row(23), "-- more --") != 0);

    win_print(&m, 0, A_TEXT, "line 150");     /* arrives while scrolled back */
    win_render(&m, "00:00", &g);
    CHECK(strcmp(row(22), "line 138") == 0);  /* the view stays put */

    for (i = 0; i < 20; i++) win_key(&m, SC_UP, 0);
    win_render(&m, "00:00", &g);
    CHECK(strcmp(row(1), "line 51") == 0);    /* the oldest kept line */

    win_key(&m, SC_DOWN, 0);
    win_render(&m, "00:00", &g);
    CHECK(strcmp(row(1), "line 62") == 0);
    win_key(&m, SC_HOME, 0);
    win_render(&m, "00:00", &g);
    CHECK(strcmp(row(22), "line 150") == 0 && strstr(row(23), "more") == 0);

    win_init(&m);                             /* fewer lines than the body */
    win_print(&m, 0, A_TEXT, "only");
    win_key(&m, SC_UP, 0);
    CHECK(m.w[0].scroll == 0);
    win_render(&m, "00:00", &g);
    CHECK(strcmp(row(22), "only") == 0 && row(21)[0] == 0);
}

static void test_input(void)
{
    char longtext[WIN_INPUT + 20];
    int col;
    win_init(&m);
    CHECK(win_key(&m, SC_RETURN, 13) == K_NONE);      /* empty: nothing */
    type("helo");
    win_key(&m, SC_LEFT, 0);
    type("l");
    CHECK(strcmp(m.input, "hello") == 0 && m.pos == 4);
    win_key(&m, SC_BACKSPACE, 8);
    CHECK(strcmp(m.input, "helo") == 0);
    win_key(&m, SC_DELETE, 127);
    CHECK(strcmp(m.input, "hel") == 0 && m.len == 3);
    col = win_render(&m, "00:00", &g);
    CHECK(strcmp(row(24), "[control] hel") == 0 && col == 13);
    CHECK(g.at[24][13] == A_CURSOR);
    CHECK(win_key(&m, SC_RETURN, 13) == K_ENTER);
    win_clear_input(&m);
    CHECK(m.len == 0 && m.input[0] == 0);

    memset(longtext, 'a', sizeof longtext - 1);       /* the limit holds */
    longtext[sizeof longtext - 1] = 0;
    type(longtext);
    CHECK(m.len == WIN_INPUT);
    col = win_render(&m, "00:00", &g);
    CHECK(col == 79 && g.at[24][79] == A_CURSOR);     /* scrolled sideways */
    CHECK(m.first == WIN_INPUT - (WIN_COLS - 1 - 10));
    win_key(&m, SC_ENTER, 13);
    m.max = 5;
    win_clear_input(&m);
    type("123456");
    CHECK(m.len == 5);
}

static void test_panel(void)
{
    char b[16];
    int i;
    win_init(&m);
    win_open(&m, W_CHANNEL, 0, "Public");
    win_panel(&m, 0, A_HI, "Link: Modem 1, 19200 baud, connected");
    win_panel(&m, 2, A_DIM, "Commands: /name");
    CHECK(m.panel_rows == 3 && win_rows(&m, 0) == WIN_BODY - 4 && win_rows(&m, 1) == WIN_BODY);
    for (i = 0; i < 40; i++) {
        sprintf(b, "log %d", i);
        win_print(&m, 0, A_TEXT, b);
    }
    win_render(&m, "00:00", &g);
    CHECK(strcmp(row(1), "Link: Modem 1, 19200 baud, connected") == 0 && g.at[1][0] == A_HI);
    CHECK(row(2)[0] == 0 && strcmp(row(3), "Commands: /name") == 0);
    CHECK(g.ch[4][0] == '-' && g.ch[4][79] == '-' && g.at[4][0] == A_DIM);
    CHECK(strcmp(row(5), "log 22") == 0 && strcmp(row(22), "log 39") == 0);
    win_key(&m, SC_UP, 0);                    /* half of 18 rows */
    win_render(&m, "00:00", &g);
    CHECK(strcmp(row(22), "log 30") == 0);
    for (i = 0; i < 10; i++) win_key(&m, SC_UP, 0);
    win_render(&m, "00:00", &g);
    CHECK(strcmp(row(5), "log 0") == 0);      /* the oldest, under the ruler */
    win_show(&m, 1);                          /* other windows: no panel */
    win_render(&m, "00:00", &g);
    CHECK(strcmp(row(1), "") == 0 && g.ch[4][0] == ' ');
}

static void test_modal(void)
{
    static const char *const lines[] = {"Head", "  one", "  two", "  three", "  4", "  5", "  6",
                                        "  7", "  8", "  9", "  10", "  11", "  12", "  13", "  14",
                                        "  15", "  16", "  17", "  18", "  19", "  20", "  21", "  22"};
    int r;
    win_init(&m);
    for (r = 0; r < 30; r++) win_print(&m, 0, A_TEXT, "Xyz under the box");
    CHECK(win_key(&m, SC_HELP, 0) == K_HELP);
    win_modal(&m, "Help", lines, 23);
    win_render(&m, "12:34", &g);
    for (r = 1; r <= 23; r++) CHECK(g.ch[r][0] == ' ' && g.ch[r][WIN_COLS - 1] == ' ');   /* nothing peeks out */
    CHECK(strncmp(row(1), "   Help", 7) == 0 && g.at[1][10] == A_BAR);
    CHECK(strcmp(row(2), "   Head") == 0 && g.at[2][3] == A_HI);
    CHECK(strcmp(row(3), "     one") == 0 && g.at[3][5] == A_TEXT);
    CHECK(strncmp(row(23), "   Up/Down: more", 16) == 0);
    win_key(&m, SC_DOWN, 0);
    win_key(&m, SC_DOWN, 0);
    win_key(&m, SC_DOWN, 0);                  /* 23 lines, 21 shown: stops at 2 */
    CHECK(m.modal_top == 2);
    win_render(&m, "12:34", &g);
    CHECK(strcmp(row(22), "     22") == 0);
    type("x");                                /* any other key closes, and is not typed */
    CHECK(m.modal == 0 && m.len == 0);
    win_modal(&m, "Help", lines, 3);
    win_render(&m, "12:34", &g);
    CHECK(strncmp(row(23), "   Any key: close", 17) == 0);
    win_key(&m, SC_HELP, 0);                  /* Help again closes */
    CHECK(m.modal == 0);
}

int main(void)
{
    test_open_and_show();
    test_panel();
    test_unread();
    test_wrap();
    test_scroll();
    test_input();
    test_modal();
    return CHECK_DONE();
}
