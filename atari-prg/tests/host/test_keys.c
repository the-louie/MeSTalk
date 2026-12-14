/* keys.c: the Swedish layout over TOS's table. */
#include "keys.c"
#include "check.h"

int main(void)
{
    CHECK(keys_map(KEYS_SE, 0x08, KS_SHIFT, '&') == '/');      /* Shift+7 gives / on a Swedish keyboard */
    CHECK(keys_map(KEYS_SE, 0x08, 0, '7') == '7');
    CHECK(keys_map(KEYS_SE, 0x03, KS_SHIFT, '@') == '"');      /* Shift+2 */
    CHECK(keys_map(KEYS_SE, 0x0b, KS_SHIFT, ')') == '=');      /* Shift+0 */
    CHECK(keys_map(KEYS_SE, 0x0c, KS_SHIFT, '_') == '?');
    CHECK(keys_map(KEYS_SE, 0x1a, 0, '[') == 0x86);            /* å */
    CHECK(keys_map(KEYS_SE, 0x28, 0, '\'') == 0x84);           /* ä */
    CHECK(keys_map(KEYS_SE, 0x27, 0, ';') == 0x94);            /* ö */
    CHECK(keys_map(KEYS_SE, 0x27, KS_SHIFT, ':') == 0x99);     /* Ö */
    CHECK(keys_map(KEYS_SE, 0x27, KS_CAPS, ';') == 0x99);      /* Caps Lock: Ö */
    CHECK(keys_map(KEYS_SE, 0x10, KS_CAPS, 'q') == 'Q');
    CHECK(keys_map(KEYS_SE, 0x02, KS_CAPS, '1') == '1');
    CHECK(keys_map(KEYS_SE, 0x35, KS_SHIFT, '?') == '_');      /* Shift+- */
    CHECK(keys_map(KEYS_SE, 0x60, 0, '\\') == '<');            /* the key left of Z */
    CHECK(keys_map(KEYS_SE, 0x60, KS_SHIFT, '|') == '>');
    CHECK(keys_map(KEYS_SE, 0x2b, KS_ALT | KS_SHIFT, 0) == '@');
    CHECK(keys_map(KEYS_SE, 0x1a, KS_ALT, 0) == '[');
    CHECK(keys_map(KEYS_SE, 0x1b, KS_ALT | KS_SHIFT, 0) == '}');
    CHECK(keys_map(KEYS_SE, 0x2e, KS_CTRL, 3) == 3);           /* Control+C: TOS's */
    CHECK(keys_map(KEYS_SE, 0x3b, 0, 0) == 0);                 /* F1: no character */
    CHECK(keys_map(KEYS_SE, 0x1c, 0, 13) == 13);               /* Return */
    CHECK(keys_map(KEYS_TOS, 0x08, KS_SHIFT, '&') == '&');
    /* the other layouts */
    CHECK(keys_map(KEYS_DE, 0x29, 0, '`') == '#');            /* the German '#' key */
    CHECK(keys_map(KEYS_DE, 0x04, KS_SHIFT, '#') == 0xdd);     /* Shift+3: section sign */
    CHECK(keys_map(KEYS_DE, 0x15, 0, 'y') == 'z');             /* QWERTZ */
    CHECK(keys_map(KEYS_DE, 0x1a, KS_ALT, 0) == '@');
    CHECK(keys_map(KEYS_US, 0x08, KS_SHIFT, '&') == '&');
    CHECK(keys_map(KEYS_US, 0x03, KS_SHIFT, '"') == '@');
    CHECK(keys_map(KEYS_UK, 0x03, KS_SHIFT, '@') == '"');
    CHECK(keys_map(KEYS_NO, 0x27, 0, ';') == 0xb3);            /* ø */
    CHECK(keys_map(KEYS_NO, 0x28, KS_CAPS, '\'') == 0x92);     /* Caps: Æ */
    CHECK(keys_map(KEYS_DK, 0x27, 0, ';') == 0x91);            /* æ */
    CHECK(keys_map(KEYS_DK, 0x28, KS_SHIFT, '"') == 0xb2);     /* Ø */
    CHECK(keys_map(KEYS_DK, 0x04, KS_SHIFT, '#') == 0x9c);     /* £ */
    CHECK(keys_map(KEYS_DK, 0x2b, 0, '#') == '#');
    CHECK(keys_map(KEYS_SE, 0x48, KS_SHIFT, '8') == '8');      /* Shift+Up: TOS's, no table digit */
    CHECK(keys_map(KEYS_SE, 0x48, KS_SHIFT, 0) == 0);
    CHECK(keys_map(KEYS_IT, 0x28, KS_SHIFT, '"') == '#');      /* Italian: Shift+a-grave */
    CHECK(keys_map(KEYS_IT, 0x28, 0, '\'') == 0x85);           /* a-grave */
    CHECK(keys_map(KEYS_IT, 0x27, KS_SHIFT, ':') == '@');
    CHECK(keys_map(KEYS_IT, 0x08, KS_SHIFT, '&') == '/');
    CHECK(keys_map(KEYS_IT, 0x1b, 0, ']') == '+');
    CHECK(keys_parse("it") == KEYS_IT);
    CHECK(keys_parse("se") == KEYS_SE && keys_parse("DK") == KEYS_DK && keys_parse("tos") == KEYS_TOS);
    CHECK(keys_parse("sv") == -1 && keys_parse("") == -1 && keys_parse("see") == -1);
    CHECK(keys_name(KEYS_NO)[0] == 'n' && keys_title(KEYS_DE)[0] == 'G');
    return CHECK_DONE();
}
