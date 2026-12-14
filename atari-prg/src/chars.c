/* UTF-8 to the Atari character set (see chars.h). Most of these codes
 * match code page 437; ß (0x9e), ø and Ø (0xb3, 0xb2) are the Atari's own. */
#include "chars.h"

static const struct { unsigned short u; unsigned char st; } map[] = {
    {0xe5, 0x86}, {0xe4, 0x84}, {0xf6, 0x94},   /* å ä ö */
    {0xc5, 0x8f}, {0xc4, 0x8e}, {0xd6, 0x99},   /* Å Ä Ö */
    {0xe9, 0x82}, {0xc9, 0x90}, {0xfc, 0x81},   /* é É ü */
    {0xdc, 0x9a}, {0xe8, 0x8a}, {0xe0, 0x85},   /* Ü è à */
    {0xe6, 0x91}, {0xc6, 0x92}, {0xf8, 0xb3},   /* æ Æ ø */
    {0xd8, 0xb2}, {0xdf, 0x9e}, {0xf1, 0xa4},   /* Ø ß ñ */
};

int utf8_to_st(char *dst, int max, const char *src, int n)
{
    const unsigned char *p = (const unsigned char *)src, *end = p + n;
    int out = 0;
    while (p < end && out < max) {
        unsigned char c = *p++;
        unsigned long u;
        int more, i;
        if (c < 0x80) {
            dst[out++] = (char)(c < 32 ? ' ' : c);   /* no control codes on screen */
            continue;
        }
        if ((c & 0xe0) == 0xc0) { u = c & 0x1f; more = 1; }
        else if ((c & 0xf0) == 0xe0) { u = c & 0x0f; more = 2; }
        else if ((c & 0xf8) == 0xf0) { u = c & 0x07; more = 3; }
        else { dst[out++] = '?'; continue; }          /* a stray continuation byte */
        for (i = 0; i < more && p < end && (*p & 0xc0) == 0x80; i++) u = (u << 6) | (*p++ & 0x3f);
        if (i < more) { dst[out++] = '?'; continue; } /* cut short */
        dst[out] = '?';
        for (i = 0; i < (int)(sizeof map / sizeof map[0]); i++)
            if (map[i].u == u) dst[out] = (char)map[i].st;
        out++;
    }
    dst[out] = 0;
    return out;
}

/* The UTF-8 form of one Atari character: 1 or 2 bytes into b. */
static int enc(unsigned char c, unsigned char *b)
{
    int i;
    if (c < 0x80) {
        b[0] = c;
        return 1;
    }
    for (i = 0; i < (int)(sizeof map / sizeof map[0]); i++)
        if (map[i].st == c) {
            b[0] = (unsigned char)(0xc0 | (map[i].u >> 6));
            b[1] = (unsigned char)(0x80 | (map[i].u & 0x3f));
            return 2;
        }
    b[0] = '?';
    return 1;
}

int st_to_utf8(char *dst, int max, const char *src)
{
    int out = 0;
    while (*src) {
        unsigned char b[2];
        int k = enc((unsigned char)*src++, b);
        if (out + k > max) break;
        dst[out++] = (char)b[0];
        if (k == 2) dst[out++] = (char)b[1];
    }
    dst[out] = 0;
    return out;
}

int st_utf8_len(const char *src)
{
    int n = 0;
    unsigned char b[2];
    while (*src) n += enc((unsigned char)*src++, b);
    return n;
}
