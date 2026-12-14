/* MESTALK.INF: the settings kept between runs, a text file of
 * "name=value" lines in the root of the drive MeSTalk runs from.
 * Unknown lines are skipped, so older and newer files still load. */
#ifndef SETTINGS_H
#define SETTINGS_H

#define SETTINGS_FILE "\\MESTALK.INF"
#define SETTINGS_MAX 1536     /* bytes read or written */
#define SETTINGS_SCOPES 16    /* channels with a scope of their own */
#define SETTINGS_NAME 32      /* a channel or region name, with its NUL */

typedef struct settings_s {
    int keys;                 /* KEYS_*: the keyboard layout */
    int tz;                   /* hours from UTC for the Atari's clock (/tz), -12..14 */
    /* per-channel flood scopes: "chscope=<region> <channel>" lines;
     * an empty channel name marks a free entry */
    char scope_chan[SETTINGS_SCOPES][SETTINGS_NAME];
    char scope_region[SETTINGS_SCOPES][SETTINGS_NAME];
} settings_t;

/* The region for channel name (Atari characters), or 0 */
const char *settings_scope(const settings_t *s, const char *chan);
/* Sets (region) or clears (region 0) channel name's scope; -1 if all
 * SETTINGS_SCOPES are taken */
int settings_set_scope(settings_t *s, const char *chan, const char *region);

void settings_default(settings_t *s);
void settings_parse(settings_t *s, const char *buf, int len);    /* over the defaults */
int settings_format(const settings_t *s, char *buf, int max);    /* its length */

/* SETTINGS_FILE on the current drive (GEMDOS; not in host tests) */
void settings_load(settings_t *s);          /* defaults if there is none */
int settings_save(const settings_t *s);     /* 0, or -1: write-protected, full */

#endif
