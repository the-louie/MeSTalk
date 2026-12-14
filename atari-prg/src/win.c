/* irssi-style windows: the model and its rendering (see win.h). */
#include "win.h"

#include "rt.h"

static void copy_name(char *dst, const char *src)
{
    int i;
    for (i = 0; i < WIN_NAME && src[i]; i++) dst[i] = src[i];
    dst[i] = 0;
}

void win_init(win_model *m)
{
    memset(m, 0, sizeof *m);
    m->w[0].kind = W_CONTROL;
    copy_name(m->w[0].name, "control");
    m->max = WIN_INPUT;
}

int win_open(win_model *m, short kind, short id, const char *name)
{
    int i;
    for (i = 1; i < WIN_MAX; i++)
        if (m->w[i].kind == W_FREE) {
            win_t *w = &m->w[i];
            memset(w, 0, sizeof *w);
            w->kind = kind;
            w->id = id;
            copy_name(w->name, name);
            return i;
        }
    return -1;
}

void win_close(win_model *m, int wi)
{
    if (wi <= 0 || wi >= WIN_MAX) return;
    m->w[wi].kind = W_FREE;
    m->w[wi].unread = 0;
    if (m->cur == wi) win_show(m, 0);
}

void win_clear(win_model *m, int wi)
{
    if (wi < 0 || wi >= WIN_MAX) return;
    m->w[wi].head = m->w[wi].count = m->w[wi].scroll = m->w[wi].unread = 0;
}

int win_next(const win_model *m, int step)
{
    int i = m->cur, n;
    for (n = 0; n < WIN_MAX; n++) {
        i = (i + step + WIN_MAX) % WIN_MAX;
        if (m->w[i].kind != W_FREE) return i;
    }
    return m->cur;
}

int win_find(const win_model *m, short kind, short id)
{
    int i;
    for (i = 0; i < WIN_MAX; i++)
        if (m->w[i].kind == kind && m->w[i].id == id) return i;
    return -1;
}

/* A fresh blank line at the newest end of the ring. */
static win_line *new_line(win_model *m, int wi)
{
    win_t *w = &m->w[wi];
    win_line *l = &w->lines[w->head];
    memset(l->ch, ' ', WIN_COLS);
    memset(l->at, A_TEXT, WIN_COLS);
    w->head = (short)(w->head + 1 == WIN_LINES ? 0 : w->head + 1);
    if (w->count < WIN_LINES) w->count++;
    w->total++;
    /* Scrolled back: keep the same lines in view, unless at the oldest */
    if (w->scroll) {
        int most = w->count - win_rows(m, wi);
        w->scroll = (short)(w->scroll + 1 > most ? most : w->scroll + 1);
    }
    if (w->scroll < 0) w->scroll = 0;
    if (wi != m->cur) w->unread++;
    return l;
}

/* Puts text into lines from column col, wrapping at word boundaries; the
 * continuation lines start at column indent. l is the current line. */
static void flow(win_model *m, int wi, win_line *l, int col, int indent,
                 unsigned char attr, const char *text)
{
    const unsigned char *p = (const unsigned char *)text;
    if (indent > WIN_COLS / 2) indent = WIN_COLS / 2;
    while (*p) {
        int room = WIN_COLS - col, n = 0, cut;
        while (p[n] && n <= room) n++;
        if (n <= room) {
            cut = n;                          /* the rest fits */
        } else {
            cut = room;                       /* break at the last space */
            while (cut > 0 && p[cut] != ' ' && p[cut - 1] != ' ') cut--;
            if (cut == 0) cut = room;         /* one long word: split it */
        }
        memcpy(l->ch + col, p, cut);
        memset(l->at + col, attr, cut);
        p += cut;
        while (*p == ' ') p++;
        if (*p) {
            l = new_line(m, wi);
            col = indent;
        }
    }
}

static int put(win_line *l, int col, unsigned char attr, const char *s)
{
    while (*s && col < WIN_COLS) {
        l->ch[col] = (unsigned char)*s++;
        l->at[col++] = attr;
    }
    return col;
}

unsigned long win_msg(win_model *m, int wi, const char *hhmm, const char *nick, const char *text)
{
    win_line *l = new_line(m, wi);
    unsigned long serial = m->w[wi].total;
    int col = put(l, 0, A_DIM, hhmm);
    col++;
    if (nick && *nick) {
        col = put(l, col, A_DIM, "<");
        col = put(l, col, A_NICK, nick);
        col = put(l, col, A_DIM, ">");
        col++;
    }
    flow(m, wi, l, col, col, A_TEXT, text);
    return serial;
}

unsigned long win_print(win_model *m, int wi, unsigned char attr, const char *text)
{
    win_line *l = new_line(m, wi);
    unsigned long serial = m->w[wi].total;
    flow(m, wi, l, 0, 0, attr, text);
    return serial;
}

int win_mark(win_model *m, int wi, unsigned long serial, const char *mark)
{
    win_t *w = &m->w[wi];
    unsigned long back = w->total - serial;      /* 0: the newest line */
    int idx, col, n = 0;
    win_line *l;
    if (back >= (unsigned long)w->count) return -1;
    idx = w->head - 1 - (int)back;
    if (idx < 0) idx += WIN_LINES;
    l = &w->lines[idx];
    /* the text must stop before the mark area (a mark is always DIM) */
    for (col = WIN_COLS - WIN_MARK - 1; col < WIN_COLS; col++)
        if (l->ch[col] != ' ' && l->at[col] != A_DIM) return -1;
    if (l->ch[WIN_COLS - WIN_MARK - 1] != ' ') return -1;
    while (mark[n]) n++;
    if (n > WIN_MARK) n = WIN_MARK;
    memset(l->ch + WIN_COLS - WIN_MARK, ' ', WIN_MARK);
    memset(l->at + WIN_COLS - WIN_MARK, A_TEXT, WIN_MARK);
    memcpy(l->ch + WIN_COLS - n, mark, n);
    memset(l->at + WIN_COLS - n, A_DIM, n);
    return 0;
}

int win_rows(const win_model *m, int wi)
{
    return wi == 0 && m->panel_rows ? WIN_BODY - m->panel_rows - 1 : WIN_BODY;
}

void win_panel(win_model *m, int r, unsigned char attr, const char *text)
{
    int i;
    if (r < 0 || r >= WIN_PANEL) return;
    for (i = 0; i < WIN_COLS && text[i]; i++) m->panel[r][i] = text[i];
    m->panel[r][i] = 0;
    m->panel_at[r] = attr;
    if (m->panel_rows < r + 1) m->panel_rows = (short)(r + 1);
}

void win_show(win_model *m, int wi)
{
    if (wi < 0 || wi >= WIN_MAX || m->w[wi].kind == W_FREE) return;
    m->cur = (short)wi;
    m->w[wi].unread = 0;
}

void win_scroll(win_model *m, int n)
{
    win_t *w = &m->w[m->cur];
    int s = w->scroll + n, most = w->count - win_rows(m, m->cur);
    if (s > most) s = most;
    if (s < 0) s = 0;
    w->scroll = (short)s;
}

void win_bottom(win_model *m) { m->w[m->cur].scroll = 0; }

void win_clear_input(win_model *m)
{
    m->len = m->pos = m->first = 0;
    m->input[0] = 0;
}

void win_modal(win_model *m, const char *title, const char *const *lines, int n)
{
    m->modal = lines;
    m->modal_title = title;
    m->modal_n = (short)n;
    m->modal_top = 0;
}

int win_key(win_model *m, unsigned char scan, unsigned char ascii)
{
    if (m->modal) {                       /* the box takes every key */
        int most = m->modal_n > WIN_MODAL_ROWS ? m->modal_n - WIN_MODAL_ROWS : 0;
        if (scan == SC_UP && !ascii) {
            if (m->modal_top > 0) m->modal_top--;
        } else if (scan == SC_DOWN && !ascii) {
            if (m->modal_top < most) m->modal_top++;
        } else {
            m->modal = 0;
        }
        return K_CHANGED;
    }
    if (scan == SC_HELP && !ascii) return K_HELP;
    if (scan >= SC_F1 && scan <= SC_F10 && !ascii) {
        win_show(m, scan - SC_F1);
        return K_CHANGED;
    }
    if (scan >= SC_ALT1 && scan <= SC_ALT1 + 9 && !ascii) {   /* Alt+1..0, as irssi */
        win_show(m, scan - SC_ALT1);
        return K_CHANGED;
    }
    if (scan >= SC_CTRL + SC_F1 && scan <= SC_CTRL + SC_F10 && !ascii) {   /* F11-F20 */
        win_show(m, 10 + scan - SC_CTRL - SC_F1);
        return K_CHANGED;
    }
    switch (scan) {
    case SC_UP: win_scroll(m, win_rows(m, m->cur) / 2); return K_CHANGED;
    case SC_DOWN: win_scroll(m, -(win_rows(m, m->cur) / 2)); return K_CHANGED;
    case SC_HOME: win_bottom(m); return K_CHANGED;
    case SC_LEFT: if (m->pos > 0) m->pos--; return K_CHANGED;
    case SC_RIGHT: if (m->pos < m->len) m->pos++; return K_CHANGED;
    case SC_RETURN:
    case SC_ENTER:
        return m->len ? K_ENTER : K_NONE;
    case SC_BACKSPACE:
        if (m->pos > 0) {
            memmove(m->input + m->pos - 1, m->input + m->pos, m->len - m->pos + 1);
            m->pos--;
            m->len--;
        }
        return K_CHANGED;
    case SC_DELETE:
        if (m->pos < m->len) {
            memmove(m->input + m->pos, m->input + m->pos + 1, m->len - m->pos);
            m->len--;
        }
        return K_CHANGED;
    }
    if (ascii >= 32 && ascii != 127 && m->len < m->max) {
        memmove(m->input + m->pos + 1, m->input + m->pos, m->len - m->pos + 1);
        m->input[m->pos++] = (char)ascii;
        m->len++;
        return K_CHANGED;
    }
    return K_NONE;
}

static void fill(win_grid *g, int row, unsigned char attr)
{
    memset(g->ch[row], ' ', WIN_COLS);
    memset(g->at[row], attr, WIN_COLS);
}

static int gput(win_grid *g, int row, int col, unsigned char attr, const char *s)
{
    while (*s && col < WIN_COLS) {
        g->ch[row][col] = (unsigned char)*s++;
        g->at[row][col++] = attr;
    }
    return col;
}

static int gnum(win_grid *g, int row, int col, unsigned char attr, int v)
{
    char b[8];
    b[fmt_uint(b, (unsigned long)v, 1)] = 0;
    return gput(g, row, col, attr, b);
}

int win_render(win_model *m, const char *hhmm, win_grid *g)
{
    const win_t *w = &m->w[m->cur];
    int r, col, i, act = 0, shown, prompt, top = 1, rows = win_rows(m, m->cur);

    /* title */
    fill(g, 0, A_BAR);
    col = gput(g, 0, 1, A_BAR, "MeSTalk - ");
    gput(g, 0, col, A_BAR, w->name);

    /* F1: the panel and a ruler first */
    if (rows < WIN_BODY) {
        for (r = 0; r < m->panel_rows; r++) {
            fill(g, top, A_TEXT);
            gput(g, top++, 0, m->panel_at[r], m->panel[r]);
        }
        memset(g->ch[top], '-', WIN_COLS);
        memset(g->at[top++], A_DIM, WIN_COLS);
    }
    /* body: the newest lines at the bottom, `scroll` lines back */
    for (r = 0; r < rows; r++) {
        int back = w->scroll + (rows - 1 - r);   /* 0 = newest */
        fill(g, top + r, A_TEXT);
        if (back < w->count) {
            int idx = w->head - 1 - back;
            if (idx < 0) idx += WIN_LINES;
            memcpy(g->ch[top + r], w->lines[idx].ch, WIN_COLS);
            memcpy(g->at[top + r], w->lines[idx].at, WIN_COLS);
        }
    }

    /* status: [12:34] [F2 Public] [Act: 3,5] [more] */
    fill(g, 23, A_BAR);
    col = gput(g, 23, 1, A_BAR, "[");
    col = gput(g, 23, col, A_BAR, hhmm);
    col = gput(g, 23, col, A_BAR, "] [F");
    col = gnum(g, 23, col, A_BAR, m->cur + 1);
    col = gput(g, 23, col, A_BAR, " ");
    col = gput(g, 23, col, A_BAR, w->name);
    col = gput(g, 23, col, A_BAR, "]");
    for (i = 0; i < WIN_MAX; i++)
        if (m->w[i].kind != W_FREE && m->w[i].unread) {
            col = gput(g, 23, col, A_BAR, act++ ? "," : " [Act: ");
            col = gnum(g, 23, col, A_BARHI, i + 1);
        }
    if (act) col = gput(g, 23, col, A_BAR, "]");
    if (w->scroll) gput(g, 23, col, A_BARHI, " -- more --");

    if (m->modal) {                       /* rows 1-23: title, 21 lines, hint */
        int r, c;
        for (r = 1; r <= 23; r++)
            for (c = 0; c < WIN_COLS; c++) {   /* the edge columns blank too: no text peeks out */
                g->ch[r][c] = ' ';
                g->at[r][c] = c < 1 || c >= WIN_COLS - 1 ? A_TEXT
                    : (r == 1 || r == 23 || c < 2 || c >= WIN_COLS - 2) ? A_BAR : A_TEXT;
            }
        gput(g, 1, 3, A_BAR, m->modal_title);
        for (r = 0; r < WIN_MODAL_ROWS && m->modal_top + r < m->modal_n; r++) {
            const char *t = m->modal[m->modal_top + r];
            for (c = 0; t[c] && 3 + c < WIN_COLS - 3; c++) {   /* 74 columns */
                g->ch[2 + r][3 + c] = (unsigned char)t[c];
                g->at[2 + r][3 + c] = t[0] == ' ' ? A_TEXT : A_HI;
            }
        }
        gput(g, 23, 3, A_BAR, m->modal_n > WIN_MODAL_ROWS ? "Up/Down: more   any other key: close"
                                                          : "Any key: close");
    }

    /* input: "[name] text", scrolled sideways to keep the cursor in view */
    fill(g, 24, A_TEXT);
    col = gput(g, 24, 0, A_HI, "[");
    col = gput(g, 24, col, A_HI, w->name);
    prompt = gput(g, 24, col, A_HI, "] ");
    shown = WIN_COLS - 1 - prompt;
    {
        int first = m->first;
        if (m->pos < first) first = m->pos;
        if (m->pos > first + shown) first = m->pos - shown;
        m->first = (short)first;   /* remembered for the next frame */
        for (i = 0; i < shown && first + i < m->len; i++) g->ch[24][prompt + i] = (unsigned char)m->input[first + i];
        g->at[24][prompt + m->pos - first] = A_CURSOR;
        return prompt + m->pos - first;
    }
}
