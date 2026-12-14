/* The protocol code against utils/sim/companionsim.py under Hatari, on
 * Modem 1: DEVICE_QUERY and APP_START out (mcp.c's encoders), DEVICE_INFO
 * and SELF_INFO back through the frame reader and decoder. */
#include "mcp.h"
#include "rt.h"
#include "serial.h"
#include "testlib.h"

static long hz200(void) { return *(volatile long *)0x4ba; }
static long now(void) { return Supexec(hz200); }

static mcp_reader rd;
static mcp_event ev;
static unsigned char out[MCP_MAX_WIRE];

/* Reads until a frame with this code decodes; 0 on timeout (10 s). */
static int wait_for(unsigned char code)
{
    unsigned char buf[64];
    long t0 = now();
    while (now() - t0 < 2000) {
        int i, n = serial_read(buf, sizeof buf);
        for (i = 0; i < n; i++) {
            int len = mcp_feed(&rd, buf[i]);
            if (len && mcp_decode(rd.buf, len, &ev) == 0 && ev.code == code) return 1;
        }
        if (!n) Vsync();
    }
    return 0;
}

static int streq(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

int main(void)
{
    t_open();
    mcp_reader_init(&rd);
    t_check(serial_open_port(SERIAL_MODEM1) == 0);

    serial_write(out, mcp_device_query(out));
    t_check(wait_for(MCP_DEVICE_INFO));
    t_check(ev.u.dev.fw_ver == 13);
    t_check(streq(ev.u.dev.version, "v1.19.0-sim"));

    serial_write(out, mcp_app_start(out, "MeSTalk"));
    t_check(wait_for(MCP_SELF_INFO));
    t_check(streq(ev.u.self.name, "Stand-in radio"));
    t_check(ev.u.self.freq == 869525UL && ev.u.self.bw == 62500UL);
    t_check(ev.u.self.sf == 8 && ev.u.self.cr == 8);
    t_check(rd.skipped == 0 && rd.oversize == 0);

    serial_close();
    return t_done();
}
