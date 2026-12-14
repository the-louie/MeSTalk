/* MeshCore text is UTF-8; the Atari's font is its own 8-bit set. */
#ifndef CHARS_H
#define CHARS_H

/* Converts UTF-8 src (n bytes) into the Atari character set in dst (room
 * for max bytes plus a NUL): ASCII as is, the Swedish and a few common
 * accented letters to their Atari codes, anything else (and broken UTF-8)
 * to '?', one per character. Returns the length written. */
int utf8_to_st(char *dst, int max, const char *src, int n);

/* The other way, for sending: src (NUL-terminated, Atari set) into UTF-8
 * in dst (room for max bytes plus a NUL). An Atari character with no
 * mapping becomes '?'. A character that would not fit whole is left out,
 * and everything after it. Returns the length written. */
int st_to_utf8(char *dst, int max, const char *src);

/* How many UTF-8 bytes st_to_utf8 would write for src. */
int st_utf8_len(const char *src);

#endif
