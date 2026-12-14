/* The 80x25 character grid on the Atari's screen (TOS only): the system
 * font from Line-A, drawn straight into screen memory, only the cells that
 * changed since the last draw. ST Medium (4 colours, 8x8 font) and ST High
 * (mono, 8x16 font); ST Low has 40 columns, so the program switches it to
 * Medium and back at exit. */
#ifndef CON_H
#define CON_H

#include "win.h"

int con_init(void);           /* 0 ok, -1 no usable font */
void con_exit(void);          /* resolution, palette and cursor back */
int con_rez(void);            /* 1 Medium, 2 High: what is in use */
void con_draw(const win_grid *g);   /* draws the cells that changed */
void con_invalidate(void);    /* the next draw redraws every cell */

/* For tests: 1 when the screen cell holds exactly what drawing ch in attr
 * puts there. */
int con_peek(int row, int col, unsigned char ch, unsigned char attr);

#endif
