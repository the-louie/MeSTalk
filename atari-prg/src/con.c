/* The character grid on screen (see con.h). */
#include "con.h"

#include "rt.h"
#include "tos.h"

/* GEM font header fields */
#define FH_FIRST 36
#define FH_LAST 38
#define FH_DATA 76
#define FH_WIDTH 80
#define FH_HEIGHT 82

static unsigned char *scr;
static short rez, old_rez = -1, height, first, last, stride;
static const unsigned char *font;
static short old_pal[4];
static win_grid shadow;
static short valid;

/* Light text on dark blue with inverse bars, after the Atari 8-bit BBS
 * screens in the inspiration images. ST values (3 bits a gun). */
static const short pal[4] = {0x002, 0x467, 0x777, 0x750};
/* Per attribute: ink and paper colour in Medium; inverse in High */
static const unsigned char ink[] = {1, 1, 2, 3, 0, 0, 0};
static const unsigned char paper[] = {0, 0, 0, 0, 1, 3, 2};
static const unsigned char inverse[] = {0, 0, 0, 0, 1, 1, 1};

static const unsigned char *const *linea_fonts(void)
{
    register const unsigned char *const *a1 __asm__("a1");
    __asm__ volatile(".short 0xa000" : "=r"(a1) : : "d0", "d1", "d2", "a0", "a2", "cc", "memory");
    return a1;  /* 6x6, 8x8, 8x16 font headers */
}

int con_init(void)
{
    const unsigned char *h;
    int i;

    rez = Getrez();
    if (rez == 0) {               /* ST Low: 40 columns are too few */
        old_rez = 0;
        Setscreen(-1L, -1L, 1);
        rez = 1;
    }
    if (rez != 1 && rez != 2) return -1;
    h = linea_fonts()[rez == 2 ? 2 : 1];
    if (!h) return -1;
    first = *(const short *)(h + FH_FIRST);
    last = *(const short *)(h + FH_LAST);
    font = *(const unsigned char *const *)(h + FH_DATA);
    stride = *(const short *)(h + FH_WIDTH);
    height = *(const short *)(h + FH_HEIGHT);
    if (!font || height != (rez == 2 ? 16 : 8)) return -1;
    scr = (unsigned char *)Logbase();
    Cconws("\033f");              /* the VT52 cursor off */
    if (rez == 1)
        for (i = 0; i < 4; i++) old_pal[i] = (short)Setcolor(i, pal[i]);
    valid = 0;
    return 0;
}

void con_exit(void)
{
    int i;
    if (rez == 1)
        for (i = 0; i < 4; i++) Setcolor(i, old_pal[i]);
    if (old_rez == 0) Setscreen(-1L, -1L, 0);
    Cconws("\033E\033e");         /* clear, cursor back on */
}

int con_rez(void) { return rez; }

void con_invalidate(void) { valid = 0; }

static unsigned char glyph(unsigned char ch, int y)
{
    if (ch < first || ch > last) ch = ' ';
    return font[mulu16((unsigned short)y, (unsigned short)stride) + (ch - first)];
}

/* The screen address of a cell's top row; in Medium plane 1 is at +2. */
static unsigned char *cell(int row, int col)
{
    if (rez == 2) return scr + mulu16((unsigned short)row, 16 * 80) + col;
    return scr + mulu16((unsigned short)row, 8 * 160) + (col >> 1) * 4 + (col & 1);
}

/* The glyph's first row; the next rows follow `stride` bytes apart. */
static const unsigned char *glyph_col(unsigned char ch)
{
    if (ch < first || ch > last) ch = ' ';
    return font + (ch - first);
}

/* One cell: no call and no multiply per glyph row. Medium: each plane byte
 * is (glyph & ink mask) | (~glyph & paper mask). */
static void put(int row, int col, unsigned char ch, unsigned char at)
{
    unsigned char *p = cell(row, col);
    const unsigned char *f = glyph_col(ch);
    short st = stride, y;
    if (rez == 2) {
        unsigned char x = inverse[at] ? 0xff : 0;
        for (y = 0; y < 16; y++, p += 80, f += st) *p = *f ^ x;
    } else {
        unsigned char i0 = (ink[at] & 1) ? 0xff : 0, i1 = (ink[at] & 2) ? 0xff : 0;
        unsigned char b0 = (paper[at] & 1) ? 0xff : 0, b1 = (paper[at] & 2) ? 0xff : 0;
        for (y = 0; y < 8; y++, p += 160, f += st) {
            unsigned char g = *f, n = (unsigned char)~g;
            p[0] = (unsigned char)((g & i0) | (n & b0));
            p[2] = (unsigned char)((g & i1) | (n & b1));
        }
    }
}

void con_draw(const win_grid *g)
{
    int r, c;
    for (r = 0; r < WIN_ROWS; r++)
        for (c = 0; c < WIN_COLS; c++)
            if (!valid || g->ch[r][c] != shadow.ch[r][c] || g->at[r][c] != shadow.at[r][c]) {
                put(r, c, g->ch[r][c], g->at[r][c]);
                shadow.ch[r][c] = g->ch[r][c];
                shadow.at[r][c] = g->at[r][c];
            }
    valid = 1;
}

int con_peek(int row, int col, unsigned char ch, unsigned char at)
{
    const unsigned char *p = cell(row, col);
    int y;
    if (rez == 2) {
        unsigned char x = inverse[at] ? 0xff : 0;
        for (y = 0; y < 16; y++, p += 80)
            if (*p != (unsigned char)(glyph(ch, y) ^ x)) return 0;
    } else {
        for (y = 0; y < 8; y++, p += 160) {
            unsigned char gl = glyph(ch, y), n = (unsigned char)~gl;
            if (p[0] != (unsigned char)(((ink[at] & 1) ? gl : 0) | ((paper[at] & 1) ? n : 0))) return 0;
            if (p[2] != (unsigned char)(((ink[at] & 2) ? gl : 0) | ((paper[at] & 2) ? n : 0))) return 0;
        }
    }
    return 1;
}
