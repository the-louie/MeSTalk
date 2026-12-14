/* MESTALK.INF under TOS: no file gives the defaults; a saved layout
 * loads back; the file is the plain text a user can edit. */
#include "keys.h"
#include "rt.h"
#include "settings.h"
#include "testlib.h"
#include "tos.h"

int main(void)
{
    settings_t s;
    char buf[SETTINGS_MAX];
    long h, n;
    t_open();
    Fdelete(SETTINGS_FILE);
    settings_load(&s);
    t_check(s.keys == KEYS_SE);                   /* no file */
    s.keys = KEYS_DK;
    t_check(settings_save(&s) == 0);
    s.keys = KEYS_US;
    settings_load(&s);
    t_check(s.keys == KEYS_DK);
    h = Fopen(SETTINGS_FILE, 0);
    t_check(h >= 0);
    n = Fread((short)h, sizeof buf - 1, buf);
    Fclose((short)h);
    buf[n > 0 ? n : 0] = 0;
    t_check(n > 0 && memcmp(buf + n - 9, "keys=dk\r\n", 9) == 0);
    return t_done();
}
