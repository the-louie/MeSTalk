/* The irssi-style windows: a pure model (host-tested) rendered into an
 * 80x25 character grid that con.c puts on screen.
 *
 *   row 0       title bar: the current window's name
 *   rows 1-22   the window's lines, newest at the bottom; scrollback (in
 *               F1, a status panel and a ruler come first)
 *   row 23      status bar: clock, window, activity ("Act: 2,5"), "more"
 *   row 24      input line: "[name] " and the text being typed
 *
 * Window 0 is F1, the control window; windows 1-19 are F2-F20, one per
 * channel or direct chat (F11-F20 are Ctrl+F1-F10). Text is in the Atari character set. */
#ifndef WIN_H
#define WIN_H

#define WIN_COLS 80
#define WIN_ROWS 25
#define WIN_BODY 22           /* rows 1..22 */
#define WIN_MAX 20            /* F1..F10, then Ctrl+F1..F10 as F11..F20 */
#define WIN_LINES 100         /* scrollback per window, wrapped lines */
#define WIN_NAME 24
#define WIN_INPUT 160         /* MeshCore's MAX_TEXT_LEN */
#define WIN_PANEL 6           /* fixed status rows at the top of F1 */

/* Cell attributes; con.c maps them to colours (or inverse in mono) */
enum { A_TEXT, A_DIM, A_HI, A_NICK, A_BAR, A_BARHI, A_CURSOR };

enum { W_FREE, W_CONTROL, W_CHANNEL, W_DIRECT };

typedef struct {
    unsigned char ch[WIN_COLS];
    unsigned char at[WIN_COLS];
} win_line;

typedef struct {
    short kind;
    short id;                 /* channel index, or a contact slot */
    char name[WIN_NAME + 1];
    win_line lines[WIN_LINES];
    short head, count;        /* ring: the oldest line is (head - count) */
    short scroll;             /* lines scrolled back from the newest */
    short unread;             /* lines added while not shown */
    unsigned long total;      /* lines ever added: a line's serial number */
} win_t;

typedef struct {
    win_t w[WIN_MAX];
    short cur;
    char input[WIN_INPUT + 1];
    short len, pos;           /* input length and cursor */
    short max;                /* input limit, at most WIN_INPUT */
    short first;              /* first input byte shown (long lines) */
    /* F1's status panel: rows shown above its log, then a ruler */
    short panel_rows;
    unsigned char panel_at[WIN_PANEL];
    char panel[WIN_PANEL][WIN_COLS + 1];
    /* a modal box over the windows (Help): lines, how many, first shown;
     * none when lines is 0 */
    const char *const *modal;
    const char *modal_title;
    short modal_n, modal_top;
} win_model;

typedef struct {
    unsigned char ch[WIN_ROWS][WIN_COLS];
    unsigned char at[WIN_ROWS][WIN_COLS];
} win_grid;

void win_init(win_model *m);
/* A new window for a channel or direct chat; returns its number (1-9) or
 * -1 when all are taken. */
int win_open(win_model *m, short kind, short id, const char *name);
int win_find(const win_model *m, short kind, short id);   /* -1: none */
void win_close(win_model *m, int w);      /* frees it; F1 if it was shown. Not 0 */
void win_clear(win_model *m, int w);      /* forgets its lines */
/* Opens a modal box with n lines (kept, not copied): Up/Down scroll it, any
 * other key closes it. A line not starting with a space is a heading. */
void win_modal(win_model *m, const char *title, const char *const *lines, int n);
#define WIN_MODAL_ROWS 21     /* lines shown at once */
int win_next(const win_model *m, int step);   /* the open window step (+1/-1) away, wrapping */

/* A message: "HH:MM <nick> text", wrapped at 80 columns with the
 * continuation lines indented under the text. nick may be 0. */
unsigned long win_msg(win_model *m, int w, const char *hhmm, const char *nick, const char *text);
/* A plain line in one attribute (status and control output), wrapped. */
unsigned long win_print(win_model *m, int w, unsigned char attr, const char *text);
/* Both return the serial number of the message's first line, for
 * win_mark(). */

/* Marks a message's first line at its right edge (columns 68-79), e.g.
 * "[delivered]"; the previous mark is replaced. Returns 0, or -1 when the
 * line has scrolled out of the window or its text reaches column 67. */
#define WIN_MARK 12
int win_mark(win_model *m, int w, unsigned long serial, const char *mark);

/* Sets F1's panel row r (0..WIN_PANEL-1) and makes at least r+1 rows show. */
void win_panel(win_model *m, int r, unsigned char attr, const char *text);
int win_rows(const win_model *m, int w);   /* log rows window w shows */

void win_show(win_model *m, int w);        /* switch; clears its unread */
void win_scroll(win_model *m, int lines);  /* + back in time, - forward */
void win_bottom(win_model *m);

/* Keys: the scancode and the ASCII code Bconin returns. */
enum { K_NONE, K_ENTER, K_CHANGED, K_HELP };
#define SC_F1 0x3b
#define SC_F10 0x44
#define SC_ALT1 0x78          /* Alt+1..Alt+0: 0x78..0x81 */
#define SC_CTRL 0x80         /* main adds it to F1-F10 with Ctrl held: TOS gives no code of its own */
#define SC_UP 0x48
#define SC_DOWN 0x50
#define SC_LEFT 0x4b
#define SC_RIGHT 0x4d
#define SC_HOME 0x47          /* Clr/Home */
#define SC_DELETE 0x53
#define SC_BACKSPACE 0x0e
#define SC_RETURN 0x1c
#define SC_ENTER 0x72         /* keypad */
#define SC_HELP 0x62
#define SC_UNDO 0x61
#define SC_ESC 0x01
/* Edits the input line, switches windows (F1-F10), scrolls (Up/Down half
 * a page, Clr/Home to the newest). K_ENTER: the line is complete in
 * m->input (m->len bytes); win_clear_input() empties it. */
int win_key(win_model *m, unsigned char scan, unsigned char ascii);
void win_clear_input(win_model *m);

/* The whole screen, with the clock "HH:MM" in the status bar. Returns the
 * input cursor's column (row 24). */
int win_render(win_model *m, const char *hhmm, win_grid *g);

#endif
