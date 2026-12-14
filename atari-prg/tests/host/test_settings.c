/* settings.c: MESTALK.INF in and out. */
#include <string.h>

#include "keys.c"
#include "settings.c"
#include "check.h"

int main(void)
{
    settings_t s, t;
    char buf[SETTINGS_MAX];
    int n;
    settings_default(&s);
    CHECK(s.keys == KEYS_SE);
    settings_parse(&s, "keys=de\r\n", 9);
    CHECK(s.keys == KEYS_DE);
    settings_parse(&s, "# hello\nfont=big\nkeys=NO", 25);       /* comment, unknown, no newline */
    CHECK(s.keys == KEYS_NO);
    settings_parse(&s, "keys=klingon\r\n", 14);                 /* bad value: kept */
    CHECK(s.keys == KEYS_NO);
    s.keys = KEYS_DK;
    n = settings_format(&s, buf, sizeof buf);
    CHECK(n > 0 && n < SETTINGS_MAX);
    settings_default(&t);
    settings_parse(&t, buf, n);
    CHECK(t.keys == KEYS_DK);
    CHECK(settings_format(&s, buf, 10) == 10);
    settings_default(&s);                                       /* time zone */
    s.tz = -5;
    n = settings_format(&s, buf, sizeof buf);
    settings_default(&t);
    settings_parse(&t, buf, n);
    CHECK(t.tz == -5);
    settings_parse(&t, "tz=+14\r\n", 7);
    CHECK(t.tz == 14);
    settings_parse(&t, "tz=+15\r\ntz=x\r\n", 14);              /* ignored */
    CHECK(t.tz == 14);
    settings_default(&s);                                       /* channel scopes */
    CHECK(settings_set_scope(&s, "#test-se-jkp", "se-jkp") == 0);
    CHECK(settings_set_scope(&s, "Public", "se") == 0);
    CHECK(settings_set_scope(&s, "Public", "se-jkg") == 0);     /* changed, not added */
    n = settings_format(&s, buf, sizeof buf);
    settings_default(&t);
    settings_parse(&t, buf, n);
    CHECK(strcmp(settings_scope(&t, "#test-se-jkp"), "se-jkp") == 0);
    CHECK(strcmp(settings_scope(&t, "Public"), "se-jkg") == 0 && !settings_scope(&t, "Jkpg"));
    CHECK(settings_set_scope(&t, "Public", 0) == 0 && !settings_scope(&t, "Public"));
    settings_parse(&t, "chscope=se My Club\r\n", 20);          /* names with spaces */
    CHECK(strcmp(settings_scope(&t, "My Club"), "se") == 0);
    {
        int i;
        char name[8] = "c0";
        settings_default(&t);
        for (i = 0; i < SETTINGS_SCOPES; i++) {
            name[1] = (char)('a' + i);
            CHECK(settings_set_scope(&t, name, "se") == 0);
        }
        CHECK(settings_set_scope(&t, "one more", "se") == -1);
    }                  /* cut, never past max */
    return CHECK_DONE();
}
