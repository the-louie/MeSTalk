/* mcp.c against frames built the way upstream MeshCore a366955c writes them
 * (examples/companion_radio/MyMesh.cpp): each fixture below appends its
 * fields in the source's order, so the decoder's offsets are checked
 * against an independent layout. */
#include <string.h>

#include "mcp.c"
#include "check.h"

static unsigned char f[256];
static int n;

static void b(unsigned v) { f[n++] = (unsigned char)v; }
static void u32(unsigned long v) { b(v); b(v >> 8); b(v >> 16); b(v >> 24); }
static void bytes(const void *p, int k) { memcpy(f + n, p, k); n += k; }
static void zpad(const char *s, int k)      /* strzcpy into a k-byte field */
{
    memset(f + n, 0, k);
    memcpy(f + n, s, strlen(s) < (size_t)k ? strlen(s) : (size_t)k - 1);
    n += k;
}
static void text(const char *s) { bytes(s, (int)strlen(s)); }

static mcp_event ev;
static int dec(void) { return mcp_decode(f, n, &ev); }

static void test_self_info(void)
{
    unsigned char key[32];
    int i;
    for (i = 0; i < 32; i++) key[i] = (unsigned char)(0xa0 + i);
    n = 0;
    b(MCP_SELF_INFO); b(1 /* ADV_TYPE_CHAT */); b(22); b(30);
    bytes(key, 32);
    u32((unsigned long)57781234L); u32((unsigned long)-12345678L);   /* lat, lon x 1e6 */
    b(0); b(0); b(0); b(0);                     /* multi_acks .. manual_add */
    u32(869525UL); u32(62500UL); b(8); b(8);    /* 869.525 MHz, 62.5 kHz, SF8, CR8 */
    text("Atari Mega STE");
    CHECK(dec() == 0 && ev.code == MCP_SELF_INFO);
    CHECK(ev.u.self.tx_power == 22 && ev.u.self.max_tx_power == 30);
    CHECK(memcmp(ev.u.self.pub_key, key, 32) == 0);
    CHECK(ev.u.self.lat == 57781234L && ev.u.self.lon == -12345678L);
    CHECK(ev.u.self.freq == 869525UL && ev.u.self.bw == 62500UL);
    CHECK(ev.u.self.sf == 8 && ev.u.self.cr == 8);
    CHECK(strcmp(ev.u.self.name, "Atari Mega STE") == 0);
    n -= 15;                                    /* cut into the radio fields */
    CHECK(dec() == -1);
}

static void test_device_info(void)
{
    n = 0;
    b(MCP_DEVICE_INFO); b(13); b(175); b(40);
    u32(123456UL);                              /* BLE PIN */
    zpad("30 Sep 2026", 12);
    zpad("Seeed Xiao S3 WIO", 40);
    zpad("v1.19.0", 20);
    b(0); b(0);                                 /* v9+, v10+ */
    CHECK(dec() == 0 && ev.code == MCP_DEVICE_INFO);
    CHECK(ev.u.dev.fw_ver == 13 && ev.u.dev.max_contacts == 350 && ev.u.dev.max_channels == 40);
    CHECK(strcmp(ev.u.dev.build_date, "30 Sep 2026") == 0);
    CHECK(strcmp(ev.u.dev.manufacturer, "Seeed Xiao S3 WIO") == 0);
    CHECK(strcmp(ev.u.dev.version, "v1.19.0") == 0);
}

static void test_contacts(void)
{
    unsigned char key[32], path[64];
    memset(key, 0x5c, 32);
    key[0] = 0x11;
    memset(path, 0x77, 64);
    n = 0;
    b(MCP_CONTACTS_START); u32(3);
    CHECK(dec() == 0 && ev.u.count == 3);

    n = 0;
    b(MCP_CONTACT); bytes(key, 32); b(1); b(0); b(0xff); bytes(path, 64);
    zpad("Erik handheld", 32);
    u32(1765400000UL); u32((unsigned long)57700000L); u32((unsigned long)14100000L); u32(1765400100UL);
    CHECK(n == 148);                            /* a CONTACT frame is 148 bytes */
    CHECK(dec() == 0 && ev.code == MCP_CONTACT);
    CHECK(ev.u.contact.pub_key[0] == 0x11 && ev.u.contact.type == 1);
    CHECK(ev.u.contact.path_len == -1);
    CHECK(strcmp(ev.u.contact.name, "Erik handheld") == 0);
    CHECK(ev.u.contact.last_advert == 1765400000UL && ev.u.contact.lastmod == 1765400100UL);
    CHECK(ev.u.contact.lat == 57700000L && ev.u.contact.lon == 14100000L);
    n--;
    CHECK(dec() == -1);

    n = 0;
    b(MCP_END_OF_CONTACTS); u32(1765400100UL);
    CHECK(dec() == 0 && ev.u.lastmod == 1765400100UL);
}

static void test_messages(void)
{
    static const unsigned char pre[6] = {1, 2, 3, 4, 5, 6};

    n = 0;                                      /* onChannelMessageRecv, v3 */
    b(MCP_CHANNEL_MSG_V3); b((unsigned char)-26); b(0); b(0);
    b(2); b(3); b(MCP_TXT_PLAIN); u32(1765401234UL);
    text("Kalle: hej från Jönköping");
    CHECK(dec() == 0 && ev.code == MCP_CHANNEL_MSG_V3);
    CHECK(ev.u.msg.is_channel && ev.u.msg.channel == 2 && ev.u.msg.path_len == 3);
    CHECK(ev.u.msg.snr4 == -26 && ev.u.msg.time == 1765401234UL);
    CHECK(strcmp(ev.u.msg.text, "Kalle: hej från Jönköping") == 0);
    CHECK(ev.u.msg.text_len == strlen("Kalle: hej från Jönköping"));

    n = 0;                                      /* queueMessage, v3, plain */
    b(MCP_CONTACT_MSG_V3); b(40); b(0); b(0);
    bytes(pre, 6); b(0xff); b(MCP_TXT_PLAIN); u32(1765401300UL);
    text("ping");
    CHECK(dec() == 0 && !ev.u.msg.is_channel);
    CHECK(memcmp(ev.u.msg.prefix, pre, 6) == 0 && ev.u.msg.path_len == 0xff);
    CHECK(strcmp(ev.u.msg.text, "ping") == 0 && ev.u.msg.text_len == 4);

    n = 0;                                      /* old layouts: queued before APP_START v3 */
    b(MCP_CHANNEL_MSG); b(1); b(2); b(MCP_TXT_PLAIN); u32(1765401400UL);
    text("Anna: tidig");
    CHECK(dec() == 0 && ev.code == MCP_CHANNEL_MSG && ev.u.msg.is_channel && ev.u.msg.channel == 1);
    CHECK(ev.u.msg.path_len == 2 && ev.u.msg.snr4 == 0 && ev.u.msg.time == 1765401400UL);
    CHECK(strcmp(ev.u.msg.text, "Anna: tidig") == 0);
    n = 0;
    b(MCP_CONTACT_MSG); bytes(pre, 6); b(0xff); b(MCP_TXT_PLAIN); u32(1765401401UL);
    text("tidigt");
    CHECK(dec() == 0 && !ev.u.msg.is_channel && memcmp(ev.u.msg.prefix, pre, 6) == 0);
    CHECK(strcmp(ev.u.msg.text, "tidigt") == 0);
    n = 0;
    b(MCP_CHANNEL_MSG); b(1); b(2); b(MCP_TXT_PLAIN); b(0); b(0);   /* cut short */
    CHECK(dec() == -1);

    n = 0;                                      /* signed: 4 extra bytes first */
    b(MCP_CONTACT_MSG_V3); b(40); b(0); b(0);
    bytes(pre, 6); b(0); b(MCP_TXT_SIGNED); u32(1765401301UL);
    b(9); b(9); b(9); b(9);
    text("signed");
    CHECK(dec() == 0 && strcmp(ev.u.msg.text, "signed") == 0);

    n = 0;                                      /* longest: the frame is full */
    b(MCP_CONTACT_MSG_V3); b(0); b(0); b(0);
    bytes(pre, 6); b(0); b(MCP_TXT_PLAIN); u32(0);
    while (n < MCP_MAX_FRAME) b('x');
    CHECK(dec() == 0 && ev.u.msg.text_len == 160);

    n = 0;                                      /* empty text is fine */
    b(MCP_CHANNEL_MSG_V3); b(0); b(0); b(0); b(0); b(0); b(0); u32(0);
    CHECK(dec() == 0 && ev.u.msg.text_len == 0 && ev.u.msg.text[0] == 0);
    n--;
    CHECK(dec() == -1);
}

static void test_small(void)
{
    n = 0; b(MCP_OK);
    CHECK(dec() == 0 && ev.code == MCP_OK);
    n = 0; b(MCP_ERR); b(MCP_E_NOT_FOUND);
    CHECK(dec() == 0 && ev.u.err == MCP_E_NOT_FOUND);
    n = 0; b(MCP_SENT); b(1); u32(0xdeadbeefUL); u32(12000);
    CHECK(dec() == 0 && ev.u.sent.flood == 1 && ev.u.sent.ack == 0xdeadbeefUL && ev.u.sent.timeout == 12000);
    n = 0; b(MCP_PUSH_SEND_CONFIRMED); u32(0xdeadbeefUL); u32(3456);
    CHECK(dec() == 0 && ev.u.confirmed.ack == 0xdeadbeefUL && ev.u.confirmed.trip_ms == 3456);
    n = 0; b(MCP_CURR_TIME); u32(1765409999UL);
    CHECK(dec() == 0 && ev.u.time == 1765409999UL);
    n = 0; b(MCP_NO_MORE_MESSAGES);
    CHECK(dec() == 0);
    n = 0; b(MCP_PUSH_MSG_WAITING);
    CHECK(dec() == 0 && ev.code == MCP_PUSH_MSG_WAITING);
    /* pushes a busy mesh sends unasked (docs/firmware-behaviour.md, section 3) */
    n = 0; b(MCP_PUSH_ADVERT); { int i; for (i = 0; i < 32; i++) b(i + 1); }
    CHECK(dec() == 0 && ev.u.key[0] == 1 && ev.u.key[31] == 32);
    n = 0; b(MCP_PUSH_ADVERT); b(1);
    CHECK(dec() == -1);                               /* too short for a key */
    n = 0; b(MCP_PUSH_LOG_RX_DATA); b(0xF8); b(0xA0); { int i; for (i = 0; i < 173; i++) b(i); }
    CHECK(dec() == 0 && ev.u.rx.snr4 == -8 && ev.u.rx.rssi == -96 && ev.u.rx.len == 173);
    n = 0; b(MCP_PUSH_CONTACTS_FULL);
    CHECK(dec() == 0 && ev.code == MCP_PUSH_CONTACTS_FULL);
    n = 0; b(MCP_CHANNEL_INFO); b(1); zpad("Public", 32);
    { int i; for (i = 0; i < 16; i++) b(0xee); }   /* the secret: ignored */
    CHECK(dec() == 0 && ev.u.chan.index == 1 && strcmp(ev.u.chan.name, "Public") == 0);
    n = 0; b(0x88); b(1);                       /* PUSH_CODE_LOG_RX_DATA: not ours */
    CHECK(dec() == -1 && ev.code == 0x88);
    n = 0; b(MCP_SENT); b(0);
    CHECK(dec() == -1);
}

/* Bytes as on the wire: '>' + length LE + frame (ArduinoSerialInterface). */
static unsigned char w[1024];
static int wn;
static void wire(const unsigned char *fr, int len)
{
    w[wn++] = '>'; w[wn++] = (unsigned char)len; w[wn++] = (unsigned char)(len >> 8);
    memcpy(w + wn, fr, len); wn += len;
}

static void test_reader(void)
{
    static const unsigned char ok[1] = {MCP_OK};
    static const unsigned char tm[5] = {MCP_CURR_TIME, 1, 2, 3, 4};
    unsigned char big[MCP_MAX_FRAME];
    mcp_reader r;
    int i, k, got[8], ng = 0;

    memset(big, 'z', sizeof big);
    big[0] = MCP_CONTACT_MSG_V3;
    wn = 0;
    w[wn++] = 'x'; w[wn++] = 0; w[wn++] = '<';  /* noise: 3 bytes skipped */
    wire(ok, 1);
    w[wn++] = '>'; w[wn++] = 0; w[wn++] = 0;    /* zero length: ignored */
    w[wn++] = '>'; w[wn++] = 177; w[wn++] = 0;  /* over 176: dropped */
    wire(tm, 5);
    wire(big, MCP_MAX_FRAME);

    mcp_reader_init(&r);
    for (i = 0; i < wn; i++)                    /* one byte at a time = any split */
        if ((k = mcp_feed(&r, w[i])) > 0) {
            if (ng < 8) got[ng] = k;
            if (k == 5) CHECK(memcmp(r.buf, tm, 5) == 0);
            if (k == MCP_MAX_FRAME) CHECK(memcmp(r.buf, big, MCP_MAX_FRAME) == 0);
            ng++;
        }
    CHECK(ng == 3 && got[0] == 1 && got[1] == 5 && got[2] == MCP_MAX_FRAME);
    CHECK(r.frames == 3 && r.skipped == 3 && r.oversize == 1);
}

int main(void)
{
    test_self_info();
    test_device_info();
    test_contacts();
    test_messages();
    test_small();
    test_reader();
    return CHECK_DONE();
}
