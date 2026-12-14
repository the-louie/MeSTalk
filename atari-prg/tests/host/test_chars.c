/* chars.c: UTF-8 into the Atari character set. */
#include <string.h>

#include "chars.c"
#include "check.h"

static char out[64];
static int conv(const char *s) { return utf8_to_st(out, 40, s, (int)strlen(s)); }

int main(void)
{
    CHECK(conv("hej") == 3 && strcmp(out, "hej") == 0);
    CHECK(conv("test p\xc3\xa5 kanal 2") == 15 && strcmp(out, "test p\x86 kanal 2") == 0);
    conv("\xc3\xa5\xc3\xa4\xc3\xb6\xc3\x85\xc3\x84\xc3\x96");    /* åäöÅÄÖ */
    CHECK(memcmp(out, "\x86\x84\x94\x8f\x8e\x99", 7) == 0);
    CHECK(conv("J\xc3\xb6nk\xc3\xb6ping") == 9 && strcmp(out, "J\x94nk\x94ping") == 0);
    CHECK(conv("\xe2\x82\xac 5") == 3 && strcmp(out, "? 5") == 0);      /* euro: not in the set */
    CHECK(conv("\xf0\x9f\x98\x80!") == 2 && strcmp(out, "?!") == 0);    /* emoji */
    CHECK(conv("a\x80" "b") == 3 && strcmp(out, "a?b") == 0);          /* stray byte */
    CHECK(conv("a\xc3") == 2 && strcmp(out, "a?") == 0);               /* cut short */
    CHECK(conv("tab\there") == 8 && strcmp(out, "tab here") == 0);
    {                                                                  /* max holds */
        char big[100];
        memset(big, 'x', 99);
        big[99] = 0;
        CHECK(utf8_to_st(out, 10, big, 99) == 10 && strlen(out) == 10);
    }
    /* and back */
    CHECK(st_to_utf8(out, 40, "test p\x86 kanal") == 14 && strcmp(out, "test p\xc3\xa5 kanal") == 0);
    CHECK(st_utf8_len("J\x94nk\x94ping") == 11);
    CHECK(st_to_utf8(out, 40, "\x86\x84\x94\x8f\x8e\x99") == 12);
    CHECK(strcmp(out, "\xc3\xa5\xc3\xa4\xc3\xb6\xc3\x85\xc3\x84\xc3\x96") == 0);
    CHECK(st_to_utf8(out, 40, "\x9e\xb3") == 4 && strcmp(out, "\xc3\x9f\xc3\xb8") == 0);   /* ß ø */
    CHECK(st_to_utf8(out, 40, "\xe0x") == 2 && strcmp(out, "?x") == 0);      /* unmapped */
    CHECK(st_to_utf8(out, 3, "ab\x86") == 2 && strcmp(out, "ab") == 0);       /* å does not fit */
    {   /* every mapped letter survives the round trip */
        char st[2] = {0, 0}, u[4], back[4];
        int i, ok = 1;
        for (i = 0; i < (int)(sizeof map / sizeof map[0]); i++) {
            st[0] = (char)map[i].st;
            st_to_utf8(u, 3, st);
            utf8_to_st(back, 3, u, (int)strlen(u));
            if (back[0] != st[0] || back[1]) ok = 0;
        }
        CHECK(ok);
    }
    return CHECK_DONE();
}
