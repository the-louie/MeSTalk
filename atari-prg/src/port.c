/* Finding the radio's port (see port.h). */
#include "port.h"

#include "mcp.h"
#include "rt.h"
#include "serial.h"
#include "tos.h"

long port_fast = 115200L;

static long hz200(void) { return *(volatile long *)0x4ba; }

static int open_at(int port, long baud)
{
    if (serial_open_port(port == 2 ? SERIAL_MODEM2 : SERIAL_MODEM1)) return -1;
    if (serial_set_rate(baud)) {
        serial_close();
        return -1;
    }
    return 0;
}

/* DEVICE_QUERY, then 1 s for any DEVICE_INFO frame */
static int answers(void)
{
    unsigned char out[MCP_MAX_WIRE], buf[64];
    mcp_reader rd;
    long t0;
    mcp_reader_init(&rd);
    serial_write(out, mcp_device_query(out));
    t0 = Supexec(hz200);
    while (Supexec(hz200) - t0 < PORT_WAIT) {
        int i, n = serial_read(buf, sizeof buf);
        for (i = 0; i < n; i++) {
            int len = mcp_feed(&rd, buf[i]);
            if (len && rd.buf[0] == MCP_DEVICE_INFO) return 1;
        }
        if (!n) Vsync();
    }
    return 0;
}

int port_find(int force, long *baud, int *answered)
{
    *answered = 0;
    if (force != 1 && open_at(2, port_fast) == 0) {
        *baud = port_fast;
        if ((*answered = answers()) || force == 2) return 2;
        serial_close();
    }
    if (force == 2 || open_at(1, 19200L)) {
        *baud = 0;
        return 0;
    }
    *baud = 19200L;
    *answered = answers();
    return 1;
}

const char *port_name(int port, long baud)
{
    static char b[32];
    int n;
    memcpy(b, port == 2 ? "Modem 2, " : "Modem 1, ", 9);
    n = 9 + fmt_uint(b + 9, (unsigned long)baud, 1);
    memcpy(b + n, " baud", 6);
    return b;
}
