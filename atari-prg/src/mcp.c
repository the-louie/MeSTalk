/* MeshCore companion protocol: frame reader and decoders (see mcp.h). */
#include "mcp.h"

#include "le.h"
#include "rt.h"

void mcp_reader_init(mcp_reader *r)
{
    memset(r, 0, sizeof *r);
}

int mcp_feed(mcp_reader *r, unsigned char c)
{
    switch (r->state) {
    case 0:
        if (c == '>') r->state = 1;
        else r->skipped++;
        return 0;
    case 1:
        r->len = c;
        r->state = 2;
        return 0;
    case 2:
        r->len |= (unsigned short)c << 8;
        r->got = 0;
        if (r->len == 0) {
            r->state = 0;
        } else if (r->len > MCP_MAX_FRAME) {
            /* The radio never sends this: we are out of step. Look for the
             * next '>' rather than swallow up to 64 KB. */
            r->oversize++;
            r->state = 0;
        } else {
            r->state = 3;
        }
        return 0;
    default:
        r->buf[r->got++] = c;
        if (r->got < r->len) return 0;
        r->state = 0;
        r->frames++;
        return r->len;
    }
}

int mcp_drop(mcp_reader *r)
{
    if (r->state == 0) return 0;
    r->state = 0;
    r->torn++;
    return 1;
}

/* A NUL-padded text field of up to n bytes into dst (n + 1 bytes). */
static void field(char *dst, const unsigned char *src, int n)
{
    int i;
    for (i = 0; i < n && src[i]; i++) dst[i] = (char)src[i];
    dst[i] = 0;
}

/* The rest of the frame, from p to end, as text (at most max bytes). */
static int rest(char *dst, const unsigned char *p, const unsigned char *end, int max)
{
    int n = end > p ? (int)(end - p) : 0;
    if (n > max) n = max;
    memcpy(dst, p, n);
    dst[n] = 0;
    return n;
}

/* v3: the _V3 layout (code, SNR, 2 reserved); else the old one (code
 * only), which the radio keeps for messages that came in before any
 * APP_START asked for version 3 (MyMesh.cpp formats them on arrival). */
static int msg(const unsigned char *f, int len, mcp_msg *m, int channel, int v3)
{
    const unsigned char *p = f + (v3 ? 4 : 1), *end = f + len;
    int need = (v3 ? 4 : 1) + (channel ? 1 + 1 + 1 + 4 : MCP_PREFIX + 1 + 1 + 4);

    if (len < need) return -1;
    memset(m, 0, sizeof *m);
    m->is_channel = (unsigned char)channel;
    m->snr4 = v3 ? (signed char)f[1] : 0;     /* old layout: not known */
    if (channel) m->channel = *p++;
    else {
        memcpy(m->prefix, p, MCP_PREFIX);
        p += MCP_PREFIX;
    }
    m->path_len = *p++;
    m->txt_type = *p++;
    m->time = le32(p);
    p += 4;
    if (m->txt_type == MCP_TXT_SIGNED) p += 4;      /* sender's key prefix */
    m->text_len = (unsigned char)rest(m->text, p, end, MCP_MAX_FRAME);
    return 0;
}

int mcp_decode(const unsigned char *f, int len, mcp_event *ev)
{
    if (len < 1) return -1;
    ev->code = f[0];
    switch (f[0]) {
    case MCP_OK:
    case MCP_NO_MORE_MESSAGES:
    case MCP_PUSH_MSG_WAITING:
        return 0;
    case MCP_ERR:
        ev->u.err = len >= 2 ? f[1] : 0;
        return 0;
    case MCP_CONTACTS_START:
    case MCP_END_OF_CONTACTS:
    case MCP_CURR_TIME:
        if (len < 5) return -1;
        ev->u.count = le32(f + 1);   /* count, lastmod and time share a slot */
        return 0;
    case MCP_DEFAULT_SCOPE:         /* code, then name[31] and key[16]; code alone: none */
        ev->u.scope[0] = 0;
        if (len >= 1 + 31) field(ev->u.scope, f + 1, 31);
        return 0;
    case MCP_BATT:                  /* mV, then used and total storage in KB */
        if (len < 3) return -1;
        ev->u.batt.mv = (unsigned short)(f[1] | f[2] << 8);
        ev->u.batt.used_kb = len >= 7 ? le32(f + 3) : 0;
        ev->u.batt.total_kb = len >= 11 ? le32(f + 7) : 0;
        return 0;
    case MCP_SENT:
        if (len < 10) return -1;
        ev->u.sent.flood = f[1];
        ev->u.sent.ack = le32(f + 2);
        ev->u.sent.timeout = le32(f + 6);
        return 0;
    case MCP_PUSH_ADVERT:
    case MCP_PUSH_PATH_UPDATED:
        if (len < 1 + MCP_PUB_KEY) return -1;
        memcpy(ev->u.key, f + 1, MCP_PUB_KEY);
        return 0;
    case MCP_PUSH_LOG_RX_DATA:
        if (len < 3) return -1;
        ev->u.rx.snr4 = (signed char)f[1];
        ev->u.rx.rssi = (signed char)f[2];
        ev->u.rx.len = (unsigned char)(len - 3);
        return 0;
    case MCP_PUSH_CONTACTS_FULL:
        return 0;
    case MCP_PUSH_SEND_CONFIRMED:
        if (len < 9) return -1;
        ev->u.confirmed.ack = le32(f + 1);
        ev->u.confirmed.trip_ms = le32(f + 5);
        return 0;
    case MCP_SELF_INFO: {
        mcp_self_info *s = &ev->u.self;
        const unsigned char *p = f + 4 + MCP_PUB_KEY;
        if (len < 4 + MCP_PUB_KEY + 8 + 4 + 8 + 2) return -1;
        s->adv_type = f[1];
        s->tx_power = f[2];
        s->max_tx_power = f[3];
        memcpy(s->pub_key, f + 4, MCP_PUB_KEY);
        s->lat = sle32(p);
        s->lon = sle32(p + 4);
        p += 8 + 4;               /* multi_acks, advert policy, telemetry, manual add */
        s->freq = le32(p);
        s->bw = le32(p + 4);
        s->sf = p[8];
        s->cr = p[9];
        p += 10;
        rest(s->name, p, f + len, MCP_NAME);
        return 0;
    }
    case MCP_DEVICE_INFO: {
        mcp_device_info *d = &ev->u.dev;
        if (len < 4 + 4 + 12 + 40 + 20) return -1;
        d->fw_ver = f[1];
        d->max_contacts = (unsigned short)(f[2] * 2);
        d->max_channels = f[3];
        /* f[4..7] is the BLE PIN: not kept */
        field(d->build_date, f + 8, 12);
        field(d->manufacturer, f + 20, 40);
        field(d->version, f + 60, 20);
        return 0;
    }
    case MCP_CONTACT:
    case MCP_PUSH_NEW_ADVERT: {
        mcp_contact *c = &ev->u.contact;
        const unsigned char *p = f + 1 + MCP_PUB_KEY + 3 + MCP_PATH + MCP_NAME;
        if (len < 1 + MCP_PUB_KEY + 3 + MCP_PATH + MCP_NAME + 16) return -1;
        memcpy(c->pub_key, f + 1, MCP_PUB_KEY);
        c->type = f[1 + MCP_PUB_KEY];
        c->flags = f[2 + MCP_PUB_KEY];
        c->path_len = (signed char)f[3 + MCP_PUB_KEY];
        field(c->name, f + 1 + MCP_PUB_KEY + 3 + MCP_PATH, MCP_NAME);
        c->last_advert = le32(p);
        c->lat = sle32(p + 4);
        c->lon = sle32(p + 8);
        c->lastmod = le32(p + 12);
        return 0;
    }
    case MCP_CONTACT_MSG:
        return msg(f, len, &ev->u.msg, 0, 0);
    case MCP_CHANNEL_MSG:
        return msg(f, len, &ev->u.msg, 1, 0);
    case MCP_CONTACT_MSG_V3:
        return msg(f, len, &ev->u.msg, 0, 1);
    case MCP_CHANNEL_MSG_V3:
        return msg(f, len, &ev->u.msg, 1, 1);
    case MCP_CHANNEL_INFO:
        if (len < 2 + MCP_NAME) return -1;
        ev->u.chan.index = f[1];
        field(ev->u.chan.name, f + 2, MCP_NAME);
        return 0;
    default:
        return -1;
    }
}

/* --- commands ---------------------------------------------------------- */

#define CMD_APP_START 1
#define CMD_SEND_TXT_MSG 2
#define CMD_SEND_CHANNEL_TXT_MSG 3
#define CMD_GET_CONTACTS 4
#define CMD_GET_DEVICE_TIME 5
#define CMD_SET_DEVICE_TIME 6
#define CMD_SEND_SELF_ADVERT 7
#define CMD_SET_ADVERT_NAME 8
#define CMD_SYNC_NEXT_MESSAGE 10
#define CMD_SET_RADIO_PARAMS 11
#define CMD_SET_RADIO_TX_POWER 12
#define CMD_DEVICE_QUERY 22
#define CMD_GET_CONTACT_BY_KEY 30
#define CMD_SET_CHANNEL 32
#define CMD_RESET_PATH 13
#define CMD_REMOVE_CONTACT 15
#define CMD_GET_BATT 20
#define CMD_SET_FLOOD_SCOPE_KEY 54
#define CMD_SET_DEFAULT_SCOPE 63
#define CMD_GET_DEFAULT_SCOPE 64
#define CMD_GET_CHANNEL 31

/* The frame starts at out + 3; finish() writes the header for n bytes. */
static int finish(unsigned char *out, int n)
{
    out[0] = '<';
    put_le16(out + 1, (unsigned short)n);
    return 3 + n;
}

/* Appends up to len bytes of text, never past the frame's end. */
static int add_text(unsigned char *f, int n, const char *text, int len)
{
    if (len > MCP_MAX_FRAME - n) len = MCP_MAX_FRAME - n;
    if (len > 0) memcpy(f + n, text, len);
    return n + (len > 0 ? len : 0);
}

static int strn(const char *s)
{
    int n = 0;
    while (s[n]) n++;
    return n;
}

int mcp_app_start(unsigned char *out, const char *app_name)
{
    unsigned char *f = out + 3;
    f[0] = CMD_APP_START;
    memset(f + 1, 0, 7);                        /* reserved */
    return finish(out, add_text(f, 8, app_name, strn(app_name)));
}

int mcp_device_query(unsigned char *out)
{
    out[3] = CMD_DEVICE_QUERY;
    out[4] = MCP_PROTO_VER;
    return finish(out, 2);
}

int mcp_get_contacts(unsigned char *out, unsigned long since)
{
    out[3] = CMD_GET_CONTACTS;
    if (!since) return finish(out, 1);
    put_le32(out + 4, since);
    return finish(out, 5);
}

int mcp_get_channel(unsigned char *out, unsigned char index)
{
    out[3] = CMD_GET_CHANNEL;
    out[4] = index;
    return finish(out, 2);
}

int mcp_get_contact_by_key(unsigned char *out, const unsigned char *key)
{
    out[3] = CMD_GET_CONTACT_BY_KEY;
    memcpy(out + 4, key, MCP_PUB_KEY);
    return finish(out, 1 + MCP_PUB_KEY);
}

static int one(unsigned char *out, unsigned char code)
{
    out[3] = code;
    return finish(out, 1);
}

int mcp_sync_next(unsigned char *out) { return one(out, CMD_SYNC_NEXT_MESSAGE); }
int mcp_get_time(unsigned char *out) { return one(out, CMD_GET_DEVICE_TIME); }

int mcp_send_channel(unsigned char *out, unsigned char index, unsigned long time,
                     const char *text, int len)
{
    unsigned char *f = out + 3;
    f[0] = CMD_SEND_CHANNEL_TXT_MSG;
    f[1] = MCP_TXT_PLAIN;
    f[2] = index;
    put_le32(f + 3, time);
    return finish(out, add_text(f, 7, text, len));
}

int mcp_send_direct(unsigned char *out, unsigned char attempt, unsigned long time,
                    const unsigned char *prefix, const char *text, int len)
{
    unsigned char *f = out + 3;
    f[0] = CMD_SEND_TXT_MSG;
    f[1] = MCP_TXT_PLAIN;
    f[2] = attempt;
    put_le32(f + 3, time);
    memcpy(f + 7, prefix, MCP_PREFIX);
    return finish(out, add_text(f, 7 + MCP_PREFIX, text, len));
}

int mcp_set_time(unsigned char *out, unsigned long time)
{
    out[3] = CMD_SET_DEVICE_TIME;
    put_le32(out + 4, time);
    return finish(out, 5);
}

int mcp_send_advert(unsigned char *out, int flood)
{
    out[3] = CMD_SEND_SELF_ADVERT;
    out[4] = flood ? 1 : 0;
    return finish(out, 2);
}

int mcp_set_radio(unsigned char *out, unsigned long freq, unsigned long bw,
                  unsigned char sf, unsigned char cr)
{
    unsigned char *f = out + 3;
    f[0] = CMD_SET_RADIO_PARAMS;
    put_le32(f + 1, freq);
    put_le32(f + 5, bw);
    f[9] = sf;
    f[10] = cr;
    return finish(out, 11);
}

int mcp_set_tx_power(unsigned char *out, signed char dbm)
{
    out[3] = CMD_SET_RADIO_TX_POWER;
    out[4] = (unsigned char)dbm;
    return finish(out, 2);
}

int mcp_set_name(unsigned char *out, const char *name)
{
    int n = strn(name);
    out[3] = CMD_SET_ADVERT_NAME;
    if (n > MCP_NAME - 1) n = MCP_NAME - 1;   /* node_name[32] holds 31 */
    return finish(out, add_text(out + 3, 1, name, n));
}

int mcp_set_channel(unsigned char *out, unsigned char index, const char *name,
                    const unsigned char *secret)
{
    unsigned char *f = out + 3;
    int n = strn(name), i;
    if (n > MCP_NAME - 1) n = MCP_NAME - 1;
    f[0] = CMD_SET_CHANNEL;
    f[1] = index;
    for (i = 0; i < MCP_NAME; i++) f[2 + i] = (unsigned char)(i < n ? name[i] : 0);
    memcpy(f + 2 + MCP_NAME, secret, 16);
    return finish(out, 2 + MCP_NAME + 16);
}

static int keyed(unsigned char *out, unsigned char code, const unsigned char *key)
{
    out[3] = code;
    memcpy(out + 4, key, MCP_PUB_KEY);
    return finish(out, 1 + MCP_PUB_KEY);
}

int mcp_remove_contact(unsigned char *out, const unsigned char *key) { return keyed(out, CMD_REMOVE_CONTACT, key); }
int mcp_reset_path(unsigned char *out, const unsigned char *key) { return keyed(out, CMD_RESET_PATH, key); }
int mcp_get_batt(unsigned char *out) { return one(out, CMD_GET_BATT); }

int mcp_set_default_scope(unsigned char *out, const char *name, const unsigned char *key)
{
    unsigned char *f = out + 3;
    int n, i;
    f[0] = CMD_SET_DEFAULT_SCOPE;
    if (!name) return finish(out, 1);            /* short: clears it */
    n = strn(name);
    if (n > 30) n = 30;                           /* name[31] with its NUL */
    for (i = 0; i < 31; i++) f[1 + i] = (unsigned char)(i < n ? name[i] : 0);
    memcpy(f + 32, key, 16);
    return finish(out, 1 + 31 + 16);
}

int mcp_get_default_scope(unsigned char *out) { return one(out, CMD_GET_DEFAULT_SCOPE); }

int mcp_set_scope_key(unsigned char *out, const unsigned char *key)
{
    out[3] = CMD_SET_FLOOD_SCOPE_KEY;
    out[4] = 0;
    if (!key) return finish(out, 2);             /* short: back to the default */
    memcpy(out + 5, key, 16);
    return finish(out, 2 + 16);
}
