/* The command encoders, byte for byte. Each expected frame is written out
 * as hex from how upstream MeshCore a366955c's handleCmdFrame() parses it
 * (examples/companion_radio/MyMesh.cpp): '<', length LE, code, fields LE. */
#include <stdio.h>
#include <string.h>

#include "mcp.c"
#include "check.h"

static unsigned char out[MCP_MAX_WIRE + 16];

/* Compares len bytes of out with a hex string ("3c 02 00 16 03"). */
static int same(int len, const char *hex)
{
    unsigned char want[MCP_MAX_WIRE];
    int n = 0;
    unsigned v;
    while (sscanf(hex, " %2x", &v) == 1) {
        want[n++] = (unsigned char)v;
        while (*hex == ' ') hex++;
        hex += 2;
    }
    if (len != n || memcmp(out, want, n) != 0) {
        int i;
        printf("  got  ");
        for (i = 0; i < len; i++) printf("%02x ", out[i]);
        printf("\n");
        return 0;
    }
    return 1;
}

int main(void)
{
    static const unsigned char pre[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
    char longtext[300];
    int n;

    CHECK(same(mcp_device_query(out), "3c 02 00 16 03"));
    CHECK(same(mcp_app_start(out, "MeSTalk"),
               "3c 0f 00 01 00 00 00 00 00 00 00 4d 65 53 54 61 6c 6b"));
    CHECK(same(mcp_get_contacts(out, 0), "3c 01 00 04"));
    CHECK(same(mcp_get_contacts(out, 0x69398a24UL), "3c 05 00 04 24 8a 39 69"));
    CHECK(same(mcp_get_channel(out, 2), "3c 02 00 1f 02"));
    {   /* GET_CONTACT_BY_KEY: code 30 and the whole 32-byte key */
        unsigned char key[32];
        int i, len;
        for (i = 0; i < 32; i++) key[i] = (unsigned char)(0xa0 + i);
        len = mcp_get_contact_by_key(out, key);
        CHECK(len == 36 && out[0] == 0x3c && out[1] == 33 && out[2] == 0 && out[3] == 30);
        CHECK(out[4] == 0xa0 && out[35] == 0xbf);
    }
    CHECK(same(mcp_sync_next(out), "3c 01 00 0a"));
    CHECK(same(mcp_get_time(out), "3c 01 00 05"));
    CHECK(same(mcp_set_time(out, 0x69398a24UL), "3c 05 00 06 24 8a 39 69"));
    CHECK(same(mcp_send_advert(out, 0), "3c 02 00 07 00"));
    CHECK(same(mcp_send_advert(out, 1), "3c 02 00 07 01"));
    /* 869.525 MHz -> 869525 = 0x0d4495; 62.5 kHz -> 62500 = 0xf424; SF8, CR8 */
    CHECK(same(mcp_set_radio(out, 869525UL, 62500UL, 8, 8),
               "3c 0b 00 0b 95 44 0d 00 24 f4 00 00 08 08"));
    CHECK(same(mcp_set_tx_power(out, 22), "3c 02 00 0c 16"));
    CHECK(same(mcp_set_tx_power(out, -9), "3c 02 00 0c f7"));
    CHECK(same(mcp_set_name(out, "ST"), "3c 03 00 08 53 54"));
    CHECK(same(mcp_send_channel(out, 0, 0x69398a24UL, "hej", 3),
               "3c 0a 00 03 00 00 24 8a 39 69 68 65 6a"));
    CHECK(same(mcp_send_direct(out, 0, 0x69398a24UL, pre, "hi", 2),
               "3c 0f 00 02 00 00 24 8a 39 69 11 22 33 44 55 66 68 69"));
    CHECK(same(mcp_send_direct(out, 2, 1, pre, "", 0),
               "3c 0d 00 02 00 02 01 00 00 00 11 22 33 44 55 66"));

    /* Limits: a name keeps 31 bytes; text is cut at the 176-byte frame */
    memset(longtext, 'a', sizeof longtext - 1);
    longtext[sizeof longtext - 1] = 0;
    n = mcp_set_name(out, longtext);
    CHECK(n == 3 + 1 + 31 && out[1] == 32 && out[2] == 0);
    memset(out, 0xee, sizeof out);
    n = mcp_send_channel(out, 1, 0, longtext, 299);
    CHECK(n == MCP_MAX_WIRE && out[1] == 176 && out[2] == 0);
    CHECK(out[MCP_MAX_WIRE - 1] == 'a' && out[MCP_MAX_WIRE] == 0xee);
    n = mcp_send_direct(out, 0, 0, pre, longtext, 299);
    CHECK(n == MCP_MAX_WIRE && out[3 + 13] == 'a');

    /* The reader takes our frames back if '<' is swapped for '>' */
    {
        mcp_reader r;
        int i, k = 0;
        n = mcp_set_time(out, 42);
        out[0] = '>';
        mcp_reader_init(&r);
        for (i = 0; i < n; i++) k = mcp_feed(&r, out[i]);
        CHECK(k == 5 && r.buf[0] == 6 && le32(r.buf + 1) == 42);
    }
    return CHECK_DONE();
}
