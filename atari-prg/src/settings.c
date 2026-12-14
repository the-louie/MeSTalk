/* MESTALK.INF (see settings.h) */
#include "settings.h"
#include "keys.h"
#ifndef HOST_TEST
#include "rt.h"
#include "tos.h"
#endif

static void copy(char *dst, const char *src)
{
    int i;
    for (i = 0; i < SETTINGS_NAME - 1 && src[i]; i++) dst[i] = src[i];
    dst[i] = 0;
}

static int same(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

void settings_default(settings_t *s)
{
    int i;
    s->keys = KEYS_SE;        /* the default when there is no MESTALK.INF */
    s->tz = 0;
    for (i = 0; i < SETTINGS_SCOPES; i++) s->scope_chan[i][0] = s->scope_region[i][0] = 0;
}

const char *settings_scope(const settings_t *s, const char *chan)
{
    int i;
    for (i = 0; i < SETTINGS_SCOPES; i++)
        if (s->scope_chan[i][0] && same(s->scope_chan[i], chan)) return s->scope_region[i];
    return 0;
}

int settings_set_scope(settings_t *s, const char *chan, const char *region)
{
    int i, free = -1;
    for (i = 0; i < SETTINGS_SCOPES; i++) {
        if (s->scope_chan[i][0] && same(s->scope_chan[i], chan)) {
            if (region) copy(s->scope_region[i], region);
            else s->scope_chan[i][0] = 0;
            return 0;
        }
        if (!s->scope_chan[i][0] && free < 0) free = i;
    }
    if (!region) return 0;
    if (free < 0) return -1;
    copy(s->scope_chan[free], chan);
    copy(s->scope_region[free], region);
    return 0;
}

void settings_parse(settings_t *s, const char *buf, int len)
{
    int i = 0;
    while (i < len) {
        char line[80];
        int n = 0;
        while (i < len && buf[i] != '\n' && buf[i] != '\r') {
            if (n < (int)sizeof line - 1) line[n++] = buf[i];
            i++;
        }
        while (i < len && (buf[i] == '\n' || buf[i] == '\r')) i++;
        line[n] = 0;
        if (n > 5 && line[0] == 'k' && line[1] == 'e' && line[2] == 'y' && line[3] == 's' && line[4] == '=') {
            int k = keys_parse(line + 5);
            if (k >= 0) s->keys = k;
        }
        if (n > 3 && !memcmp(line, "tz=", 3)) {
            int neg = line[3] == '-', k = 3 + (line[3] == '-' || line[3] == '+'), v = 0;
            while (line[k] >= '0' && line[k] <= '9' && v < 100) v = v * 10 + (line[k++] - '0');
            if (!line[k] && v <= (neg ? 12 : 14)) s->tz = neg ? -v : v;
        }
        if (n > 8 && !memcmp(line, "chscope=", 8)) {   /* "chscope=<region> <channel>" */
            int sp = 8;
            while (line[sp] && line[sp] != ' ') sp++;
            if (line[sp] == ' ' && line[sp + 1] && sp > 8) {
                line[sp] = 0;
                settings_set_scope(s, line + sp + 1, line + 8);
            }
        }
    }
}

static int sput(char *buf, int n, int max, const char *t)
{
    while (*t && n < max) buf[n++] = *t++;
    return n;
}

int settings_format(const settings_t *s, char *buf, int max)
{
    int n = sput(buf, 0, max, "# MeSTalk settings: name=value, one a line\r\n");
    n = sput(buf, n, max, "keys=");
    n = sput(buf, n, max, keys_name(s->keys));
    n = sput(buf, n, max, "\r\n");
    if (s->tz) {
        char t[4];
        int v = s->tz < 0 ? -s->tz : s->tz, k = 0;
        t[k++] = s->tz < 0 ? '-' : '+';
        if (v >= 10) t[k++] = (char)('0' + v / 10);
        t[k++] = (char)('0' + v % 10);
        t[k] = 0;
        n = sput(buf, n, max, "tz=");
        n = sput(buf, n, max, t);
        n = sput(buf, n, max, "\r\n");
    }
    {
        int i;
        for (i = 0; i < SETTINGS_SCOPES; i++)
            if (s->scope_chan[i][0]) {
                n = sput(buf, n, max, "chscope=");
                n = sput(buf, n, max, s->scope_region[i]);
                n = sput(buf, n, max, " ");
                n = sput(buf, n, max, s->scope_chan[i]);
                n = sput(buf, n, max, "\r\n");
            }
    }
    return n;
}

#ifndef HOST_TEST
void settings_load(settings_t *s)
{
    char buf[SETTINGS_MAX];
    long h = Fopen(SETTINGS_FILE, 0), n;
    settings_default(s);
    if (h < 0) return;
    n = Fread((short)h, sizeof buf, buf);
    Fclose((short)h);
    if (n > 0) settings_parse(s, buf, (int)n);
}

int settings_save(const settings_t *s)
{
    char buf[SETTINGS_MAX];
    int n = settings_format(s, buf, sizeof buf);
    long h = Fcreate(SETTINGS_FILE, 0), w;
    if (h < 0) return -1;
    w = Fwrite((short)h, n, buf);
    Fclose((short)h);
    return w == n ? 0 : -1;
}
#endif
