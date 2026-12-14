/* Keyboard layouts (see keys.h); the tables are generated, see keytables.h. */
#include "keys.h"
#include "keytables.h"

typedef struct {
    const char *name, *title;
    const unsigned char *norm, *shift, *alt;
} layout_t;

static const layout_t layouts[KEYS_N] = {
    {"tos", "as TOS has it", 0, 0, 0},
    {"us", "US", kb_us_norm, kb_us_shift, kb_us_alt},
    {"uk", "UK", kb_uk_norm, kb_uk_shift, kb_uk_alt},
    {"de", "German", kb_de_norm, kb_de_shift, kb_de_alt},
    {"se", "Swedish/Finnish", kb_se_norm, kb_se_shift, kb_se_alt},
    {"no", "Norwegian", kb_no_norm, kb_no_shift, kb_no_alt},
    {"dk", "Danish", kb_dk_norm, kb_dk_shift, kb_dk_alt},
    {"it", "Italian", kb_it_norm, kb_it_shift, kb_it_alt},
};

static unsigned char upper(unsigned char c)
{
    if (c >= 'a' && c <= 'z') return (unsigned char)(c - 32);
    switch (c) {
    case 0x86: return 0x8f;   /* å Å */
    case 0x84: return 0x8e;   /* ä Ä */
    case 0x94: return 0x99;   /* ö Ö */
    case 0x81: return 0x9a;   /* ü Ü */
    case 0x82: return 0x90;   /* é É */
    case 0x91: return 0x92;   /* æ Æ */
    case 0xb3: return 0xb2;   /* ø Ø */
    case 0x87: return 0x80;   /* ç Ç */
    default: return c;
    }
}

unsigned char keys_map(int layout, unsigned char scan, int shift, unsigned char tos)
{
    const layout_t *l;
    unsigned char c;
    if (layout <= KEYS_TOS || layout >= KEYS_N || scan >= 0x73 || (shift & KS_CTRL)) return tos;
    l = &layouts[layout];
    if (shift & KS_ALT) {
        const unsigned char *p;
        for (p = l->alt; *p; p += 3)
            if (*p == scan) return (shift & KS_SHIFT) ? p[2] : p[1];
        return tos;
    }
    c = (shift & KS_SHIFT) ? l->shift[scan] : l->norm[scan];
    if (!c) return tos;
    if ((shift & KS_CAPS) && !(shift & KS_SHIFT)) c = upper(c);
    return c;
}

const char *keys_name(int layout) { return layout >= 0 && layout < KEYS_N ? layouts[layout].name : "?"; }
const char *keys_title(int layout) { return layout >= 0 && layout < KEYS_N ? layouts[layout].title : "?"; }

int keys_parse(const char *s)
{
    int i, j;
    for (i = 0; i < KEYS_N; i++) {
        const char *n = layouts[i].name;
        for (j = 0; n[j] && (s[j] | 32) == n[j]; j++)
            ;
        if (!n[j] && !s[j]) return i;
    }
    return -1;
}
