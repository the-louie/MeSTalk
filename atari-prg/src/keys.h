/* Keyboard layouts: the character a key gives, from its scan code and the
 * shift state, for when TOS's own table is not the keyboard's layout (the
 * user's Mega STE has a TOS with the UK table; they type Swedish). */
#ifndef KEYS_H
#define KEYS_H

enum { KEYS_TOS, KEYS_US, KEYS_UK, KEYS_DE, KEYS_SE, KEYS_NO, KEYS_DK, KEYS_IT, KEYS_N };

#define KS_SHIFT 0x03   /* Kbshift bits: right and left Shift */
#define KS_CTRL 0x04
#define KS_ALT 0x08
#define KS_CAPS 0x10

/* The character for scan code scan with Kbshift state shift, in layout;
 * tos is what TOS gave, kept for KEYS_TOS, Control combinations, and keys
 * the table leaves 0. Atari character set (0x86 = å). */
unsigned char keys_map(int layout, unsigned char scan, int shift, unsigned char tos);

const char *keys_name(int layout);        /* "se", ... "tos" */
const char *keys_title(int layout);       /* "Swedish/Finnish", ... */
int keys_parse(const char *s);            /* a name: its layout; -1 if none */

#endif
