/* Which port the radio is on (TOS only). Stock MeshCore firmware talks at
 * 115200 baud, which only Modem 2 (the SCC) can do; a modified firmware
 * talks at 19200 on Modem 1 (the MFP stops there). port_find() asks with
 * DEVICE_QUERY on Modem 2 at 115200 first, then on Modem 1 at 19200, and
 * leaves the port that answered open. */
#ifndef PORT_H
#define PORT_H

#define PORT_WAIT 200L        /* 200 Hz ticks to wait for an answer: 1 s */

/* force: 0 try both, 1 only Modem 1, 2 only Modem 2. Returns the port left
 * open (1 or 2; *baud its speed), or 0 when none could be opened.
 * *answered says whether the radio answered there; when it did not, the
 * port tried last stays open (Modem 1 when trying both), so a radio
 * switched on later is still found by chat.c's retries. */
int port_find(int force, long *baud, int *answered);
const char *port_name(int port, long baud);   /* "Modem 2, 115200 baud" */

/* Modem 2's speed, 115200 (stock firmware's fixed rate). Tests under Hatari
 * set 57600: Hatari 2.5.0 receives nothing at 115200 (the SCC's x32 RTxC
 * clock), so 115200 itself is proven only on the Mega STE. */
extern long port_fast;

#endif
