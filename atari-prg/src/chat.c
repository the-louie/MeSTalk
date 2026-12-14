/* The session with the radio (see chat.h). */
#include "chat.h"

#include "chars.h"
#include "sha256.h"
#include "settings.h"
#include "rt.h"

/* --- small text builder -------------------------------------------------- */

typedef struct {
    char b[120];
    int n;
} sbuf;

static void s_add(sbuf *s, const char *t)
{
    while (*t && s->n < (int)sizeof s->b - 1) s->b[s->n++] = *t++;
    s->b[s->n] = 0;
}

static void s_num(sbuf *s, unsigned long v)
{
    char t[12];
    t[fmt_uint(t, v, 1)] = 0;
    s_add(s, t);
}

/* v / 1000 with the fraction's trailing zeros cut: 869525 -> "869.525",
 * 62500 -> "62.5", 250000 -> "250" */
static void s_milli(sbuf *s, unsigned long v)
{
    char t[4];
    int n = 3;
    s_num(s, v / 1000);
    if (!(v % 1000)) return;
    fmt_uint(t, v % 1000, 3);
    while (t[n - 1] == '0') n--;
    t[n] = 0;
    s_add(s, ".");
    s_add(s, t);
}

/* Hex straight into the buffer: a small initialised array on the stack
 * here made gcc 14 clear two of its bytes with one word store at an odd
 * address, an address error (bombs) on the 68000. */
static void s_hex(sbuf *s, const unsigned char *p, int n)
{
    static const char hx[] = "0123456789abcdef";
    while (n-- && s->n < (int)sizeof s->b - 2) {
        s->b[s->n++] = hx[*p >> 4];
        s->b[s->n++] = hx[*p++ & 15];
    }
    s->b[s->n] = 0;
}

static void say(chat_t *c, unsigned char attr, sbuf *s) { win_print(c->m, 0, attr, s->b); }

/* --- requests ----------------------------------------------------------- */

static unsigned char out[MCP_MAX_WIRE];

static void request(chat_t *c, int n, unsigned long now)
{
    c->send(out, n);
    c->sent_at = now;
}

static void next_channel(chat_t *c, unsigned long now)
{
    if (c->chan_next < CHAT_CHANNELS && (!c->dev.max_channels || c->chan_next < c->dev.max_channels)) {
        c->phase = CH_CHANNELS;
        request(c, mcp_get_channel(out, (unsigned char)c->chan_next), now);
    } else {
        c->phase = CH_CONTACTS;
        request(c, mcp_get_contacts(out, 0), now);
    }
}

static void sync(chat_t *c, unsigned long now)
{
    c->phase = CH_SYNC;
    c->pending = 0;
    request(c, mcp_sync_next(out), now);
}

/* Sends again whatever the current phase is waiting for. */
static void resend(chat_t *c, unsigned long now)
{
    switch (c->phase) {
    case CH_QUERY: request(c, mcp_device_query(out), now); break;
    case CH_START: request(c, mcp_app_start(out, "MeSTalk"), now); break;
    case CH_CHANNELS: next_channel(c, now); break;
    case CH_CONTACTS: request(c, mcp_get_contacts(out, 0), now); break;
    case CH_TIME: request(c, mcp_get_time(out), now); break;
    case CH_SYNC: sync(c, now); break;
    default: break;
    }
}

int chat_panel(chat_t *c);

void chat_init(chat_t *c, win_model *m, void (*send)(const unsigned char *, int), unsigned long now)
{
    int i;
    const char *link = c->link;   /* set by the caller before init */
    struct settings_s *set = c->set;
    int (*save)(const struct settings_s *) = c->save;
    void (*set_clock)(int, int, int, int, int, int) = c->set_clock;
    unsigned char clock_done = c->clock_done;
    memset(c, 0, sizeof *c);
    c->link = link;
    c->set = set;
    c->save = save;
    c->set_clock = set_clock;
    c->clock_done = clock_done;
    c->m = m;
    c->send = send;
    mcp_reader_init(&c->rd);
    for (i = 0; i < CHAT_CHANNELS; i++) c->chan_win[i] = -1;
    c->join_slot = -1;
    c->part_slot = -1;
    c->op_contact = -1;
    c->phase = CH_QUERY;
    resend(c, now);
    chat_panel(c);
}

int chat_lost(const chat_t *c)
{
    return c->phase == CH_QUERY && c->retries >= 1;
}

static int mark(chat_t *c, chat_send_t *x, const char *what);
static int queue_cmd(chat_t *c, short what, int n, unsigned long now);
static void region_key(const char *region, unsigned char key[32]);

int chat_poll(chat_t *c, unsigned long now)
{
    int said = 0, i;
    if ((long)(now - c->rx_at) >= CHAT_GAP) mcp_drop(&c->rd);
    for (i = 0; i < CHAT_SENDS; i++)   /* no answer, or no delivery, in time */
        if (c->sends[i].state != SD_FREE && (long)(now - c->sends[i].deadline) >= 0) {
            c->sends[i].state = SD_FREE;
            said = mark(c, &c->sends[i], "[failed]");
        }
    /* The radio's ROM prints its boot text on our line at every reset, and the
     * radio forgets the session (DEVICE_QUERY's version too): start again. */
    if (c->phase == CH_QUERY) c->skip_seen = c->rd.skipped;   /* boot text before the answer */
    else if (c->rd.skipped - c->skip_seen >= CHAT_BOOT) {
        short restarts = c->restarts + 1;
        win_print(c->m, 0, A_HI, "The radio restarted; starting again.");
        chat_init(c, c->m, c->send, now);
        c->restarts = restarts;
        return 1;
    }
    if (c->phase == CH_READY) {   /* keep-alive: a quiet line gets a clock question */
        if (c->probe_at && (long)(c->rx_at - c->probe_at) > 0) c->probe_at = 0, c->probes = 0;
        if (c->probe_at && (long)(now - c->probe_at) >= CHAT_RETRY) {
            if (++c->probes >= CHAT_PROBES) {
                short restarts = c->restarts;
                win_print(c->m, 0, A_HI, "Lost the radio: it stopped answering. Looking for it again.");
                chat_init(c, c->m, c->send, now);
                c->restarts = restarts;
                c->retries = 1;               /* lost: the caller may try the other port */
                return 1;
            }
            c->probe_at = 0;                  /* ask again below */
        }
        if (!c->probe_at && (long)(now - c->rx_at) >= (c->probes ? 0 : CHAT_IDLE)) {
            c->send(out, mcp_get_time(out));
            c->probe_at = now;
        }
        return said;
    }
    if ((long)(now - c->sent_at) < CHAT_RETRY) return said;
    if (++c->retries == 3) {
        win_print(c->m, 0, A_HI, "The radio does not answer; still trying.");
        said = 1;
    }
    resend(c, now);
    return said | chat_panel(c);
}

/* --- messages ----------------------------------------------------------- */

/* 1 if the contact is in the list by name (not just by key prefix) */
static int known(chat_t *c, const unsigned char *prefix)
{
    int i;
    for (i = 0; i < c->ncontacts; i++)
        if (!c->contacts[i].gone && !memcmp(c->contacts[i].prefix, prefix, MCP_PREFIX))
            return c->contacts[i].named;
    return 0;
}

/* 1 if a contact called nick is on /ignore */
static int ignored(const chat_t *c, const char *nick)
{
    int i;
    for (i = 0; i < c->ncontacts; i++)
        if (c->contacts[i].ignored && !memcmp(c->contacts[i].name, nick, strlen(nick) + 1)) return 1;
    return 0;
}

/* A CONTACT frame's details into slot i */
static void take_contact(chat_t *c, int i, const mcp_contact *x)
{
    chat_contact *k = &c->contacts[i];
    utf8_to_st(k->name, MCP_NAME, x->name, (int)strlen(x->name));
    k->named = 1;
    k->type = x->type;
    k->path_len = x->path_len;
    memcpy(k->key, x->pub_key, MCP_PUB_KEY);
    k->last_advert = x->last_advert;
    k->lat = x->lat;
    k->lon = x->lon;
}

static int contact_slot(chat_t *c, const unsigned char *prefix)
{
    int i;
    for (i = 0; i < c->ncontacts; i++)
        if (!c->contacts[i].gone && !memcmp(c->contacts[i].prefix, prefix, MCP_PREFIX)) return i;
    if (c->ncontacts == CHAT_CONTACTS) return -1;
    {   /* a sender we do not know: named by its key prefix */
        sbuf s = {{0}, 0};
        s_hex(&s, prefix, MCP_PREFIX);
        memcpy(c->contacts[c->ncontacts].prefix, prefix, MCP_PREFIX);
        memcpy(c->contacts[c->ncontacts].name, s.b, s.n + 1);
    }
    return c->ncontacts++;
}

static void deliver(chat_t *c, const mcp_msg *msg, const char *hhmm)
{
    char text[MCP_MAX_FRAME + 1];
    const char *nick = 0, *body = text;
    int w = -1, i;

    utf8_to_st(text, MCP_MAX_FRAME, msg->text, msg->text_len);
    if (msg->is_channel) {
        /* "Name: text", as the sender's radio prefixed it */
        for (i = 0; text[i] && text[i + 1]; i++)
            if (text[i] == ':' && text[i + 1] == ' ') {
                text[i] = 0;
                nick = text;
                body = text + i + 2;
                break;
            }
        if (msg->channel < CHAT_CHANNELS) {
            w = c->chan_win[msg->channel];
            if (w < 0 && (w = win_open(c->m, W_CHANNEL, msg->channel,
                                       c->chan[msg->channel][0] ? c->chan[msg->channel] : "channel")) >= 0)
                c->chan_win[msg->channel] = (short)w;
        }
    } else {
        int k = contact_slot(c, msg->prefix);
        if (k >= 0) {
            nick = c->contacts[k].name;
            w = win_find(c->m, W_DIRECT, (short)k);
            if (w < 0) w = win_open(c->m, W_DIRECT, (short)k, c->contacts[k].name);
        }
    }
    if (nick && ignored(c, nick)) return;   /* /ignore */
    if (w < 0) w = 0;                 /* no window free: the control window */
    win_msg(c->m, w, hhmm, nick, body);
    c->received++;
}

/* --- sending ----------------------------------------------------------- */

static const char *const what_name[] = {"", "/name", "/radio", "/power", "/advert", "/join", "/part", "/forget", "/resetpath", "/scope", ""};

static int mark(chat_t *c, chat_send_t *x, const char *what)
{
    if (x->what == SW_JOIN && what[1] == 'f') c->join_slot = -1;   /* refused or no answer */
    if (x->what == SW_PART && what[1] == 'f') c->part_slot = -1;
    if ((x->what == SW_FORGET || x->what == SW_RESETPATH) && what[1] == 'f') c->op_contact = -1;
    if (x->what == SW_QUIET) {        /* a channel's scope around its line */
        if (what[1] != 'f') return 0;
        win_print(c->m, 0, A_HI, "The radio did not take a channel's scope; that line went out with the radio's.");
        return 1;
    }
    if (x->what != SW_LINE) {         /* a command: say how it went */
        sbuf s = {{0}, 0};
        s_add(&s, what_name[x->what]);
        s_add(&s, what[1] == 'f' ? ": the radio refused it or did not answer." : ": done.");
        win_print(c->m, 0, what[1] == 'f' ? A_HI : A_TEXT, s.b);
        return 1;
    }
    if (win_mark(c->m, x->win, x->serial, what)) {
        /* the line is gone or full: say it on a line of its own */
        sbuf s = {{0}, 0};
        s_add(&s, "-- ");
        s_add(&s, what);
        win_print(c->m, x->win, A_DIM, s.b);
    }
    return 1;
}

/* The oldest send waiting for OK, ERR or SENT; -1 if none */
static int oldest(const chat_t *c)
{
    int i, best = -1;
    for (i = 0; i < CHAT_SENDS; i++)
        if (c->sends[i].state == SD_ANSWER && (best < 0 || c->sends[i].seq < c->sends[best].seq)) best = i;
    return best;
}

/* kind 0 OK, 1 ERR, 2 SENT (with its ack code and deadline) */
static int answer(chat_t *c, int kind, unsigned long ack, unsigned long deadline)
{
    int i = oldest(c);
    chat_send_t *x;
    if (i < 0) return 0;
    x = &c->sends[i];
    if (kind == 1) {
        x->state = SD_FREE;
        return mark(c, x, "[failed]");
    }
    if (kind == 2) {
        x->state = SD_ACK;
        x->ack = ack;
        x->deadline = deadline;
    } else {
        x->state = SD_FREE;
    }
    if (x->what == SW_SCOPE) {        /* the radio keeps the new default */
        memcpy(c->scope, c->scope_next, sizeof c->scope);
        chat_panel(c);
    }
    if (x->what == SW_FORGET && c->op_contact >= 0) {   /* gone from the radio */
        int k = c->op_contact, w = win_find(c->m, W_DIRECT, (short)k);
        if (w > 0) win_close(c->m, w);
        c->contacts[k].gone = 1;
        c->contacts[k].named = 0;
        c->op_contact = -1;
    }
    if (x->what == SW_RESETPATH && c->op_contact >= 0) {
        c->contacts[c->op_contact].path_len = -1;
        c->op_contact = -1;
    }
    if (x->what == SW_PART && c->part_slot >= 0) {   /* the radio emptied the slot */
        int j = c->part_slot;
        c->chan[j][0] = 0;
        c->nchan--;
        if (c->chan_win[j] > 0) win_close(c->m, c->chan_win[j]);
        c->chan_win[j] = -1;
        c->part_slot = -1;
    }
    if (x->what == SW_JOIN && c->join_slot >= 0) {   /* the radio stored it */
        int j = c->join_slot, w;
        memcpy(c->chan[j], c->join_name, sizeof c->join_name);
        c->nchan++;
        w = win_find(c->m, W_CHANNEL, j);
        c->chan_win[j] = (short)(w > 0 ? w : win_open(c->m, W_CHANNEL, j, c->chan[j]));
        c->join_slot = -1;
        if (c->chan_win[j] > 0) win_show(c->m, c->chan_win[j]);
    }
    if (x->what == SW_NAME || x->what == SW_RADIO || x->what == SW_POWER)
        c->send(out, mcp_app_start(out, "MeSTalk"));   /* read the settings again */
    return mark(c, x, "[sent]");
}

static int confirmed(chat_t *c, unsigned long ack)
{
    int i;
    for (i = 0; i < CHAT_SENDS; i++)
        if (c->sends[i].state == SD_ACK && c->sends[i].ack == ack) {
            c->sends[i].state = SD_FREE;
            c->delivered++;
            return mark(c, &c->sends[i], "[delivered]");
        }
    return 0;                         /* a repeated ACK, or a late one */
}

/* Seconds since 1970 to a civil date (H. Hinnant's days_from_civil, inverted),
 * in 32-bit arithmetic: fine until 2106. */
void chat_civil(unsigned long t, int *y, int *mo, int *d, int *h, int *mi, int *s)
{
    unsigned long days = t / 86400UL, sec = t % 86400UL;
    long z = (long)days + 719468L, era = z / 146097L;
    long doe = z - era * 146097L;
    long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *mo = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = (int)(yoe + era * 400 + (*mo <= 2));
    *h = (int)(sec / 3600);
    *mi = (int)(sec / 60 % 60);
    *s = (int)(sec % 60);
}

static int tz_hours(const chat_t *c)
{
    return c->set ? c->set->tz : 0;
}

/* The Atari's clock from the radio's, in local time (UTC + /tz hours), once
 * a run or when asked; a radio clock before 2026 was never set (a fresh
 * radio counts from 2024-05-15) and is left alone. Returns 1 if F1 changed. */
static int clock_from_radio(chat_t *c, unsigned long now, int asked)
{
    sbuf s = {{0}, 0};
    unsigned long t = chat_time(c, now);
    int y, mo, d, h, mi, se;
    if (!c->set_clock || (c->clock_done && !asked)) return 0;
    c->clock_done = 1;
    if (t < CHAT_CLOCK_MIN) {
        if (asked) win_print(c->m, 0, A_HI, "The radio's clock is not set, so the Atari's clock was left alone.");
        return asked;
    }
    t += (unsigned long)((long)tz_hours(c) * 3600L);
    chat_civil(t, &y, &mo, &d, &h, &mi, &se);
    c->set_clock(y, mo, d, h, mi, se);
    s_add(&s, "Clock set from the radio: ");
    s_num(&s, (unsigned long)y);
    s_add(&s, mo < 10 ? "-0" : "-");
    s_num(&s, (unsigned long)mo);
    s_add(&s, d < 10 ? "-0" : "-");
    s_num(&s, (unsigned long)d);
    s_add(&s, h < 10 ? " 0" : " ");
    s_num(&s, (unsigned long)h);
    s_add(&s, mi < 10 ? ":0" : ":");
    s_num(&s, (unsigned long)mi);
    s_add(&s, ", UTC");
    if (tz_hours(c)) {
        s_add(&s, tz_hours(c) > 0 ? "+" : "-");
        s_num(&s, (unsigned long)(tz_hours(c) < 0 ? -tz_hours(c) : tz_hours(c)));
    }
    s_add(&s, tz_hours(c) ? " (/tz)." : " (/tz sets the time zone).");
    say(c, A_TEXT, &s);
    return 1;
}

unsigned long chat_time(const chat_t *c, unsigned long now)
{
    if (!c->epoch_tick && !c->epoch) return 0;
    return c->epoch + (now - c->epoch_tick) / 200;
}

int chat_limit(const chat_t *c, int w)
{
    int n = 0;
    if (w <= 0 || c->m->w[w].kind != W_CHANNEL) return CHAT_TEXT;
    n = st_utf8_len(c->self.name);
    return CHAT_TEXT - n - 2;
}

int chat_send(chat_t *c, int w, const char *text, unsigned long now, const char *hhmm)
{
    char utf[CHAT_TEXT + 1];
    win_t *x = &c->m->w[w];
    int i, n, limit = chat_limit(c, w), scoped = 0;
    sbuf s = {{0}, 0};

    if (c->phase != CH_READY && c->phase != CH_SYNC) {
        win_print(c->m, w, A_HI, "Not connected to the radio yet.");
        return -1;
    }
    if (w <= 0 || (x->kind != W_CHANNEL && x->kind != W_DIRECT)) {
        win_print(c->m, w, A_HI, "Talk in a channel or chat window (F2-F10); commands start with /.");
        return -1;
    }
    if ((n = st_utf8_len(text)) > limit) {
        s_add(&s, "Too long by ");
        s_num(&s, (unsigned long)(n - limit));
        s_add(&s, " bytes; not sent.");
        win_print(c->m, w, A_HI, s.b);
        return -1;
    }
    {   /* room for the line, and for a channel's scope around it */
        const char *r = x->kind == W_CHANNEL && c->set && x->id < CHAT_CHANNELS ? settings_scope(c->set, c->chan[x->id]) : 0;
        int free = 0;
        for (i = 0; i < CHAT_SENDS; i++) free += c->sends[i].state == SD_FREE;
        if (free < (r ? 3 : 1)) {
            win_print(c->m, w, A_HI, "Still waiting for the radio; try again.");
            return -1;
        }
        if (r) {
            unsigned char key[32];
            region_key(r, key);
            queue_cmd(c, SW_QUIET, mcp_set_scope_key(out, key), now);
            scoped = 1;
        }
    }
    for (i = 0; i < CHAT_SENDS && c->sends[i].state != SD_FREE; i++)
        ;
    n = st_to_utf8(utf, CHAT_TEXT, text);
    if (x->kind == W_CHANNEL)
        c->send(out, mcp_send_channel(out, (unsigned char)x->id, chat_time(c, now), utf, n));
    else
        c->send(out, mcp_send_direct(out, 0, chat_time(c, now), c->contacts[x->id].prefix, utf, n));
    c->sends[i].state = SD_ANSWER;
    c->sends[i].what = SW_LINE;
    c->sends[i].win = (short)w;
    c->sends[i].seq = ++c->seq;
    c->sends[i].deadline = now + 2 * CHAT_RETRY;
    c->sends[i].serial = win_msg(c->m, w, hhmm, c->self.name, text);
    win_mark(c->m, w, c->sends[i].serial, "[...]");
    if (scoped) queue_cmd(c, SW_QUIET, mcp_set_scope_key(out, 0), now);   /* back to the default */
    return 0;
}

/* --- frames ------------------------------------------------------------- */

static void self_line(chat_t *c)
{
    sbuf s = {{0}, 0};
    s_add(&s, "Node ");
    s_add(&s, c->self.name);
    s_add(&s, ": ");
    s_milli(&s, c->self.freq);
    s_add(&s, " MHz, bandwidth ");
    s_milli(&s, c->self.bw);
    s_add(&s, " kHz, SF");
    s_num(&s, c->self.sf);
    s_add(&s, ", CR");
    s_num(&s, c->self.cr);
    s_add(&s, ", ");
    s_num(&s, c->self.tx_power);
    s_add(&s, " dBm");
    say(c, A_TEXT, &s);
}

static int frame(chat_t *c, int len, unsigned long now, const char *hhmm)
{
    mcp_event *ev = &c->ev;
    sbuf s = {{0}, 0};

    if (mcp_decode(c->rd.buf, len, ev)) return 0;
    if (ev->code < 0x80) {      /* an answer, not a push: the radio is getting on with it */
        c->retries = 0;
        c->sent_at = now;       /* so a long contact list is not asked for again */
    }
    switch (ev->code) {
    case MCP_DEVICE_INFO:
        if (c->phase != CH_QUERY) return 0;
        c->dev = ev->u.dev;
        s_add(&s, "Radio: ");
        s_add(&s, c->dev.manufacturer);
        s_add(&s, ", firmware ");
        s_add(&s, c->dev.version);
        say(c, A_TEXT, &s);
        c->phase = CH_START;
        resend(c, now);
        return 1;
    case MCP_SELF_INFO:
        if (c->phase != CH_START && c->phase != CH_READY && c->phase != CH_SYNC) return 0;
        c->self = ev->u.self;
        {   /* the node's name may be UTF-8 too */
            char t[MCP_NAME + 1];
            utf8_to_st(t, MCP_NAME, c->self.name, (int)strlen(c->self.name));
            memcpy(c->self.name, t, sizeof t);
        }
        self_line(c);
        if (c->phase == CH_START) {       /* else: a refresh after a command */
            c->chan_next = 0;
            next_channel(c, now);
        }
        return 1;
    case MCP_CHANNEL_INFO:
        if (c->phase != CH_CHANNELS || ev->u.chan.index != c->chan_next) return 0;
        utf8_to_st(c->chan[c->chan_next], MCP_NAME, ev->u.chan.name, (int)strlen(ev->u.chan.name));
        if (c->chan[c->chan_next][0]) {
            c->nchan++;
            int w = win_find(c->m, W_CHANNEL, c->chan_next);   /* kept from an earlier session */
            c->chan_win[c->chan_next] = (short)(w > 0 ? w : win_open(c->m, W_CHANNEL, c->chan_next, c->chan[c->chan_next]));
        }
        c->chan_next++;
        next_channel(c, now);
        return 1;
    case MCP_ERR:
        if (c->phase == CH_CHANNELS) {          /* past the last channel */
            c->chan_next = CHAT_CHANNELS;
            next_channel(c, now);
            return 0;
        }
        if (oldest(c) >= 0) return answer(c, 1, 0, now);
        s_add(&s, "The radio answered error ");
        s_num(&s, ev->u.err);
        say(c, A_HI, &s);
        return 1;
    case MCP_CONTACT:
        if (c->phase == CH_CONTACTS) {
            int i = contact_slot(c, ev->u.contact.pub_key);   /* no duplicates */
            if (i >= 0) take_contact(c, i, &ev->u.contact);
        } else if (c->phase >= CH_TIME) {       /* asked for after an ADVERT */
            int i = contact_slot(c, ev->u.contact.pub_key);
            if (i >= 0) {
                take_contact(c, i, &ev->u.contact);
                s_add(&s, "New contact: ");
                s_add(&s, c->contacts[i].name);
                say(c, A_TEXT, &s);
                return 1;
            }
        }
        return 0;
    case MCP_BATT:
        s_add(&s, "Battery ");
        s_num(&s, ev->u.batt.mv / 1000);
        s_add(&s, ".");
        s_num(&s, ev->u.batt.mv / 100 % 10);
        s_num(&s, ev->u.batt.mv / 10 % 10);
        s_add(&s, " V");
        if (!ev->u.batt.mv) s_add(&s, " (not measured: on USB power, or no battery)");
        if (ev->u.batt.total_kb) {
            s_add(&s, ", storage ");
            s_num(&s, ev->u.batt.used_kb);
            s_add(&s, " of ");
            s_num(&s, ev->u.batt.total_kb);
            s_add(&s, " KB used");
        }
        s_add(&s, ".");
        say(c, A_TEXT, &s);
        return 1;
    case MCP_PUSH_LOG_RX_DATA:
        c->heard++;
        return 0;
    case MCP_PUSH_ADVERT:
        c->adverts++;
        if (c->phase >= CH_TIME && !known(c, ev->u.key)) {   /* the list is loaded */
            c->send(out, mcp_get_contact_by_key(out, ev->u.key));   /* its name */
        }
        return 0;
    case MCP_PUSH_NEW_ADVERT:
        c->adverts++;
        s_add(&s, "Heard ");
        s_add(&s, ev->u.contact.name);
        s_add(&s, ", not stored by the radio");
        say(c, A_TEXT, &s);
        return 1;
    case MCP_PUSH_CONTACTS_FULL:
        if (c->full_said) return 0;
        c->full_said = 1;
        s_add(&s, "The radio's contact list is full: new nodes are not stored.");
        say(c, A_HI, &s);
        return 1;
    case MCP_END_OF_CONTACTS:
        if (c->phase != CH_CONTACTS) return 0;
        s_num(&s, (unsigned long)c->nchan);
        s_add(&s, c->nchan == 1 ? " channel, " : " channels, ");
        s_num(&s, (unsigned long)c->ncontacts);
        s_add(&s, c->ncontacts == 1 ? " contact." : " contacts.");
        say(c, A_TEXT, &s);
        c->phase = CH_TIME;
        resend(c, now);
        return 1;
    case MCP_CURR_TIME:
        if (c->phase != CH_TIME) {        /* a keep-alive answer: the clock, fresh */
            c->epoch = ev->u.time;
            c->epoch_tick = now;
            return 0;
        }
        c->epoch = ev->u.time;
        c->epoch_tick = now;
        sync(c, now);
        return clock_from_radio(c, now, 0);
    case MCP_OK:
        return answer(c, 0, 0, now);
    case MCP_SENT:
        return answer(c, 2, ev->u.sent.ack, now + ev->u.sent.timeout / 5 + CHAT_RETRY);
    case MCP_PUSH_SEND_CONFIRMED:
        return confirmed(c, ev->u.confirmed.ack);
    case MCP_CONTACT_MSG:
    case MCP_CHANNEL_MSG:
    case MCP_CONTACT_MSG_V3:
    case MCP_CHANNEL_MSG_V3:
        deliver(c, &ev->u.msg, hhmm);
        if (c->phase == CH_SYNC) sync(c, now);
        return 1;
    case MCP_DEFAULT_SCOPE:
        utf8_to_st(c->scope, MCP_NAME, ev->u.scope, (int)strlen(ev->u.scope));
        return chat_panel(c);
    case MCP_NO_MORE_MESSAGES:
        if (c->phase != CH_SYNC) return 0;
        c->phase = CH_READY;
        if (!c->scope_asked) {            /* once a session: the radio's scope, for F1 */
            c->scope_asked = 1;
            c->send(out, mcp_get_default_scope(out));
        }
        if (c->pending) sync(c, now);
        return 0;
    case MCP_PUSH_MSG_WAITING:
        if (c->phase == CH_READY) sync(c, now);
        else c->pending = 1;
        return 0;
    default:
        return 0;
    }
}

int chat_feed(chat_t *c, const unsigned char *buf, int n, unsigned long now, const char *hhmm)
{
    int i, changed = 0, any = 0;
    if (n > 0) c->rx_at = now;
    for (i = 0; i < n; i++) {
        int len = mcp_feed(&c->rd, buf[i]);
        if (len) {
            changed |= frame(c, len, now, hhmm);
            any = 1;
        }
    }
    return any ? changed | chat_panel(c) : 0;
}

/* --- F1: panel and commands --------------------------------------------- */

static int streq(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

static int panel_row(chat_t *c, int r, unsigned char attr, sbuf *s)
{
    int same = c->m->panel_rows > r && c->m->panel_at[r] == attr && streq(c->m->panel[r], s->b);
    if (same) return 0;
    win_panel(c->m, r, attr, s->b);
    return 1;
}

int chat_panel(chat_t *c)
{
    sbuf s;
    int ch = 0;
    s.n = 0;
    s.b[0] = 0;
    s_add(&s, "Link: ");
    s_add(&s, c->link ? c->link : "?");
    s_add(&s, c->phase >= CH_SYNC ? ", connected" : c->retries >= 3 ? ", the radio does not answer" : ", starting");
    ch |= panel_row(c, 0, A_HI, &s);
    s.n = 0;
    s.b[0] = 0;
    s_add(&s, "Radio: ");
    s_add(&s, c->dev.manufacturer[0] ? c->dev.manufacturer : "?");
    s_add(&s, ", firmware ");
    s_add(&s, c->dev.version[0] ? c->dev.version : "?");
    ch |= panel_row(c, 1, A_TEXT, &s);
    s.n = 0;
    s.b[0] = 0;
    s_add(&s, "Node: ");
    s_add(&s, c->self.name[0] ? c->self.name : "?");
    s_add(&s, ", key ");
    s_hex(&s, c->self.pub_key, MCP_PREFIX);
    ch |= panel_row(c, 2, A_TEXT, &s);
    s.n = 0;
    s.b[0] = 0;
    s_add(&s, "Settings: ");
    s_milli(&s, c->self.freq);
    s_add(&s, " MHz, bandwidth ");
    s_milli(&s, c->self.bw);
    s_add(&s, " kHz, SF");
    s_num(&s, c->self.sf);
    s_add(&s, ", CR");
    s_num(&s, c->self.cr);
    s_add(&s, ", ");
    s_num(&s, c->self.tx_power);
    s_add(&s, " dBm");
    if (c->scope[0]) {
        s_add(&s, ", scope ");
        s_add(&s, c->scope);
    }
    if (s.n > WIN_COLS) s.b[s.n = WIN_COLS] = 0;   /* the panel keeps 80 */
    ch |= panel_row(c, 3, A_TEXT, &s);
    s.n = 0;
    s.b[0] = 0;
    s_add(&s, "Commands: /name <name>  /radio <MHz> <kHz> <SF> <CR>  /power <dBm>  /advert");
    ch |= panel_row(c, 4, A_DIM, &s);
    s.n = 0;
    s.b[0] = 0;
    s_add(&s, "Keys: F1-F10, Ctrl+F1-F10 (F11-F20), Up/Down scroll, Clr/Home newest, /help");
    ch |= panel_row(c, 5, A_DIM, &s);
    return ch;
}

/* A decimal with up to 3 fraction digits, times 1000: "869.525" ->
 * 869525, "62.5" -> 62500, "250" -> 250000. Returns the text after it, or
 * 0 when there is no number. */
static const char *milli(const char *p, unsigned long *v)
{
    unsigned long whole = 0, frac = 0;
    int digits = 0, fd = 0;
    while (*p == ' ') p++;
    while (*p >= '0' && *p <= '9' && digits < 7) whole = whole * 10 + (unsigned long)(*p++ - '0'), digits++;
    if (*p == '.') {
        p++;
        while (*p >= '0' && *p <= '9') {
            if (fd < 3) frac = frac * 10 + (unsigned long)(*p - '0'), fd++;
            p++;
        }
    }
    if (!digits && !fd) return 0;
    if (*p && *p != ' ') return 0;
    while (fd++ < 3) frac *= 10;
    *v = whole * 1000 + frac;
    return p;
}

static const char *integer(const char *p, long *v)
{
    unsigned long m;
    int neg = 0;
    while (*p == ' ') p++;
    if (*p == '-') neg = 1, p++;
    if (!(p = milli(p, &m)) || m % 1000) return 0;
    *v = neg ? -(long)(m / 1000) : (long)(m / 1000);
    return p;
}

/* Does p start with the command word w (then a space or the end)? */
static const char *word(const char *p, const char *w)
{
    while (*w && *p == *w) p++, w++;
    if (*w || (*p && *p != ' ')) return 0;
    while (*p == ' ') p++;
    return p;
}

static int queue_cmd(chat_t *c, short what, int n, unsigned long now)
{
    int i;
    for (i = 0; i < CHAT_SENDS && c->sends[i].state != SD_FREE; i++)
        ;
    if (i == CHAT_SENDS) {
        win_print(c->m, 0, A_HI, "Still waiting for the radio; try again.");
        return 0;
    }
    c->send(out, n);
    c->sends[i].state = SD_ANSWER;
    c->sends[i].what = what;
    c->sends[i].win = 0;
    c->sends[i].seq = ++c->seq;
    c->sends[i].deadline = now + 2 * CHAT_RETRY;
    return 0;
}

/* /list: every window with its key, then channels the radio has but no
 * window shows (all of F2-F10 taken) */
static void list(chat_t *c)
{
    int i, more = 0;
    for (i = 0; i < WIN_MAX; i++) {
        const win_t *w = &c->m->w[i];
        sbuf s = {{0}, 0};
        if (w->kind == W_FREE) continue;
        s_add(&s, "F");                       /* F11-F20: Ctrl+F1-F10 */
        s_num(&s, i + 1);
        s_add(&s, i < 9 ? "   " : "  ");
        s_add(&s, w->name);
        s_add(&s, w->kind == W_CONTROL ? "" : w->kind == W_CHANNEL ? "  (channel)" : "  (direct chat)");
        if (w->unread) {
            s_add(&s, ", ");
            s_num(&s, w->unread);
            s_add(&s, " new");
        }
        win_print(c->m, 0, i == c->m->cur ? A_HI : A_TEXT, s.b);
    }
    for (i = 0; i < CHAT_CHANNELS; i++)
        if (c->chan[i][0] && c->chan_win[i] < 0) {
            sbuf s = {{0}, 0};
            if (!more++) win_print(c->m, 0, A_DIM, "On the radio, no window free:");
            s_add(&s, "      ");
            s_add(&s, c->chan[i]);
            win_print(c->m, 0, A_DIM, s.b);
        }
}

const char *const chat_help[] = {
        "Channels and chats",
        "  /join #name               join a hashtag channel; it gets a window",
        "  /part [#name]             leave this channel or #name; in a chat: close",
        "  /msg <name> [text]        chat with a contact (/query: the same)",
        "  /list                     open windows with their F key",
        "  /names [start]            contacts, with hops (/who: the same)",
        "  /whois <name>             a contact: type, key, route, advert, place",
        "  /ignore [name], /unignore <name>   hide or show a contact's lines",
        "Windows",
        "  F1-F10, Ctrl+F1-F10 (F11-F20), Alt+1-0; /win <n>|next|prev",
        "  Help key: this list in a box",
        "  /close                    close this window (a channel stays joined)",
        "  /clear                    forget this window's lines",
        "  /lastlog <text>           this window's lines that hold text",
        "Radio and node",
        "  /name <name>              the node's name, 31 bytes at most (= /nick)",
        "  /radio <MHz> <kHz> <SF> <CR>   e.g. /radio 869.525 62.5 8 8",
        "  /power <dBm>              transmit power, e.g. /power 14",
        "  /advert [flood]           announce this node (flood: across the mesh)",
        "  /forget <name>            remove a contact from the radio",
        "  /resetpath <name>         forget the route: the next message floods",
        "  /battery                  the radio's battery and storage",
        "  /scope [region|none]      flood scope: F1 the radio's, a channel its own",
        "Program",
        "  /port [1|2]               find the radio again (/reconnect: the same)",
        "  /keys us|uk|de|it|se|no|dk|tos   keyboard, kept in MESTALK.INF",
        "  /tz <hours>               time zone of the clock set from the radio",
        "  /quit                     end the program",
};
const int chat_help_n = (int)(sizeof chat_help / sizeof chat_help[0]);

static void help(chat_t *c)
{
    const char *const *h = chat_help;
    int i;
    for (i = 0; i < chat_help_n; i++)
        win_print(c->m, 0, h[i][0] == ' ' ? A_TEXT : A_HI, h[i]);
}

/* The contact whose name starts p and ends at a space or p's end, the
 * longest such (names hold spaces: "Nod 38"); case is ignored. *rest: what
 * follows. -1: none. */
static int lower(int ch) { return ch >= 'A' && ch <= 'Z' ? ch + 32 : ch; }

static int contact_named(const chat_t *c, const char *p, const char **rest)
{
    int i, best = -1, bestn = 0;
    for (i = 0; i < c->ncontacts; i++) {
        const char *a = c->contacts[i].name;
        int n = 0;
        while (a[n] && lower((unsigned char)a[n]) == lower((unsigned char)p[n])) n++;
        if (c->contacts[i].gone) continue;
        if (n && !a[n] && (!p[n] || p[n] == ' ') && n > bestn) best = i, bestn = n;
    }
    if (best >= 0) {
        p += bestn;
        while (*p == ' ') p++;
        *rest = p;
    }
    return best;
}

static const char *const type_name[] = {"node", "chat node", "repeater", "room server", "sensor"};

/* degrees x 1e6, as "57.7826" */
static void s_deg(sbuf *s, long v)
{
    char t[5];
    unsigned long a = (unsigned long)(v < 0 ? -v : v);
    if (v < 0) s_add(s, "-");
    s_num(s, a / 1000000UL);
    fmt_uint(t, a % 1000000UL / 100, 4);
    t[4] = 0;
    s_add(s, ".");
    s_add(s, t);
}

static void s_route(sbuf *s, signed char path_len)
{
    if (path_len < 0) s_add(s, "no route known (sends flood)");
    else if (!path_len) s_add(s, "direct");
    else {
        s_num(s, (unsigned long)path_len);
        s_add(s, path_len == 1 ? " hop" : " hops");
    }
}

/* "12 min ago" from seconds */
static void s_ago(sbuf *s, unsigned long sec)
{
    if (sec < 120) { s_num(s, sec); s_add(s, " s ago"); }
    else if (sec < 7200) { s_num(s, sec / 60); s_add(s, " min ago"); }
    else if (sec < 172800UL) { s_num(s, sec / 3600); s_add(s, " h ago"); }
    else { s_num(s, sec / 86400UL); s_add(s, " days ago"); }
}

static void whois(chat_t *c, int k, unsigned long now)
{
    const chat_contact *x = &c->contacts[k];
    sbuf s = {{0}, 0};
    s_add(&s, x->name);
    s_add(&s, ": ");
    s_add(&s, x->named ? type_name[x->type <= 4 ? x->type : 0] : "heard, not on the radio's list");
    s_add(&s, ", key ");
    s_hex(&s, x->prefix, MCP_PREFIX);
    if (x->ignored) s_add(&s, ", ignored");
    say(c, A_HI, &s);
    if (!x->named) return;
    s.n = 0;
    s_add(&s, "  Route: ");
    s_route(&s, x->path_len);
    say(c, A_TEXT, &s);
    if (x->last_advert) {
        unsigned long t = chat_time(c, now);
        s.n = 0;
        s_add(&s, "  Last advert: ");
        if (t >= x->last_advert) s_ago(&s, t - x->last_advert);
        else s_add(&s, "(its clock is ahead of the radio's)");
        say(c, A_TEXT, &s);
    }
    if (x->lat || x->lon) {
        s.n = 0;
        s_add(&s, "  Position: ");
        s_deg(&s, x->lat);
        s_add(&s, ", ");
        s_deg(&s, x->lon);
        say(c, A_TEXT, &s);
    }
}

/* /names [start]: three to a row, "*" marks repeaters and rooms */
#define NAMES_ROWS 40
static void names(chat_t *c, const char *start)
{
    int i, j, shown = 0, total = 0, col = 0;
    sbuf s = {{0}, 0};
    for (i = 0; i < c->ncontacts; i++) {
        const chat_contact *x = &c->contacts[i];
        if (x->gone || !x->named) continue;
        for (j = 0; start[j] && lower((unsigned char)x->name[j]) == lower((unsigned char)start[j]); j++)
            ;
        if (start[j]) continue;
        total++;
        if (shown >= 3 * NAMES_ROWS) continue;
        shown++;
        {
            sbuf cell = {{0}, 0};
            s_add(&cell, x->name);
            if (x->type == 2 || x->type == 3) s_add(&cell, "*");
            s_add(&cell, " [");
            if (x->path_len < 0) s_add(&cell, "-");
            else s_num(&cell, (unsigned long)x->path_len);
            s_add(&cell, "]");
            while (col < 2 && cell.n < 26) s_add(&cell, " ");
            s_add(&s, cell.b);
        }
        if (++col == 3) {
            say(c, A_TEXT, &s);
            s.n = 0;
            s.b[0] = 0;
            col = 0;
        }
    }
    if (col) say(c, A_TEXT, &s);
    s.n = 0;
    s_num(&s, total);
    s_add(&s, total == 1 ? " contact" : " contacts");
    if (shown < total) {
        s_add(&s, ", ");
        s_num(&s, shown);
        s_add(&s, " shown; /names <start of a name> for the rest");
    }
    s_add(&s, ". [hops], [-] no route, * repeater or room");
    say(c, A_DIM, &s);
}

/* /lastlog text: the window's lines holding text, case ignored */
#define LASTLOG_MAX 15
static void lastlog(chat_t *c, const char *needle)
{
    static char hit[LASTLOG_MAX][WIN_COLS + 1];
    win_t *w = &c->m->w[c->m->cur];
    int j, n = 0, len = (int)strlen(needle), more = 0;
    for (j = 0; j < w->count; j++) {
        const win_line *l = &w->lines[(w->head - w->count + j + 2 * WIN_LINES) % WIN_LINES];
        int a, b, found = 0;
        for (a = 0; a + len <= WIN_COLS && !found; a++) {
            for (b = 0; b < len && lower(l->ch[a + b]) == lower((unsigned char)needle[b]); b++)
                ;
            found = b == len;
        }
        if (!found) continue;
        {   /* a ring: the newest LASTLOG_MAX are kept */
            char *h = hit[(n + more) % LASTLOG_MAX];
            memcpy(h, l->ch, WIN_COLS);
            for (a = WIN_COLS; a && h[a - 1] == ' '; a--)
                ;
            h[a] = 0;
            if (n == LASTLOG_MAX) more++;
            else n++;
        }
    }
    {
        sbuf s = {{0}, 0};
        s_add(&s, "-- lastlog: ");
        s_num(&s, n + more);
        s_add(&s, n + more == 1 ? " line" : " lines");
        if (more) s_add(&s, ", the newest shown");
        win_print(c->m, c->m->cur, A_HI, s.b);
    }
    for (j = 0; j < n; j++) win_print(c->m, c->m->cur, A_DIM, hit[(more + j) % LASTLOG_MAX]);
}

/* A region name as typed: "#se-jkp" or "se-jkp" -> "se-jkp"; 0 if it is
 * not one (empty, a space, over 29 bytes) */
static const char *region_name(const char *p)
{
    int i;
    if (*p == '#') p++;
    for (i = 0; p[i]; i++)
        if (p[i] == ' ' || (unsigned char)p[i] >= 0x80) return 0;
    return i && i <= 29 ? p : 0;
}

/* A region's key: sha256("#region")[0:16], as repeaters derive it */
static void region_key(const char *region, unsigned char key[32])
{
    char t[32];
    int n = 0;
    t[n++] = '#';
    while (*region && n < 31) t[n++] = *region++;
    sha256((const unsigned char *)t, (unsigned long)n, key);
}

static void scope_command(chat_t *c, const char *p, unsigned long now)
{
    int w = c->m->cur;
    const char *r;
    sbuf s = {{0}, 0};
    if (c->m->w[w].kind == W_CHANNEL && c->m->w[w].id < CHAT_CHANNELS) {   /* this channel's own */
        const char *chan = c->chan[c->m->w[w].id];
        if (!c->set) return;
        s_add(&s, chan);
        if (!*p) {
            r = settings_scope(c->set, chan);
            s_add(&s, r ? ": scope " : ": the radio's scope, ");
            s_add(&s, r ? r : c->scope[0] ? c->scope : "none");
            s_add(&s, ".");
        } else if (!memcmp(p, "none", 5) || !memcmp(p, "default", 8)) {
            settings_set_scope(c->set, chan, 0);
            s_add(&s, ": back to the radio's scope.");
        } else if ((r = region_name(p))) {
            if (settings_set_scope(c->set, chan, r)) {
                win_print(c->m, w, A_HI, "16 channels have a scope already; clear one with /scope none.");
                return;
            }
            s_add(&s, ": scope ");
            s_add(&s, r);
            s_add(&s, "; lines sent here stay in that region.");
        } else {
            win_print(c->m, w, A_HI, "/scope <region>, e.g. /scope se-jkp; /scope none for the radio's");
            return;
        }
        if (*p && c->save && c->save(c->set)) s_add(&s, " Not saved: MESTALK.INF could not be written.");
        win_print(c->m, w, A_TEXT, s.b);
        return;
    }
    if (!*p) {                        /* the radio's, and every channel's own */
        int i;
        s_add(&s, "Radio scope: ");
        s_add(&s, c->scope[0] ? c->scope : "none");
        s_add(&s, ". In a channel window, /scope gives that channel its own.");
        say(c, A_TEXT, &s);
        for (i = 0; c->set && i < SETTINGS_SCOPES; i++)
            if (c->set->scope_chan[i][0]) {
                s.n = 0;
                s_add(&s, "  ");
                s_add(&s, c->set->scope_chan[i]);
                s_add(&s, ": ");
                s_add(&s, c->set->scope_region[i]);
                say(c, A_TEXT, &s);
            }
        return;
    }
    if (!memcmp(p, "none", 5)) {
        c->scope_next[0] = 0;
        queue_cmd(c, SW_SCOPE, mcp_set_default_scope(out, 0, 0), now);
        return;
    }
    if (!(r = region_name(p))) {
        win_print(c->m, 0, A_HI, "/scope <region>, e.g. /scope se-jkp; /scope none clears it");
        return;
    }
    {
        unsigned char key[32];
        region_key(r, key);
        memcpy(c->scope_next, r, strlen(r) + 1);
        queue_cmd(c, SW_SCOPE, mcp_set_default_scope(out, r, key), now);
    }
}

int chat_command(chat_t *c, const char *text, unsigned long now, const char *hhmm)
{
    const char *p;
    static char alias[WIN_INPUT + 8];
    win_print(c->m, 0, A_DIM, text);              /* echo, as irssi does */
    {   /* irssi's names for ours */
        static const char *const from[] = {"/nick", "/query", "/who"};
        static const char *const to[] = {"/name ", "/msg ", "/names "};
        int i;
        for (i = 0; i < 3; i++)
            if ((p = word(text, from[i]))) {
                alias[0] = 0;
                memcpy(alias, to[i], strlen(to[i]) + 1);
                memcpy(alias + strlen(to[i]), p, strlen(p) + 1);
                if (!*p) alias[strlen(to[i]) - 1] = 0;
                text = alias;
                break;
            }
    }
    if ((p = word(text, "/help"))) {
        help(c);
        return 0;
    }
    if (word(text, "/list")) {
        list(c);
        return 0;
    }
    if ((p = word(text, "/win")) || (p = word(text, "/window"))) {
        long n;
        const char *q;
        if (word(p, "next")) win_show(c->m, win_next(c->m, 1));
        else if (word(p, "prev")) win_show(c->m, win_next(c->m, -1));
        else if ((q = integer(p, &n)) && !*q && n >= 1 && n <= WIN_MAX && c->m->w[n - 1].kind != W_FREE)
            win_show(c->m, (int)n - 1);
        else win_print(c->m, 0, A_HI, "/win <1-20>, /win next or /win prev (an open window; /list)");
        return 0;
    }
    if (word(text, "/clear")) {
        win_clear(c->m, c->m->cur);
        return 0;
    }
    if (word(text, "/close")) {
        int w = c->m->cur;
        if (!w) {
            win_print(c->m, 0, A_HI, "F1 stays open; /quit ends the program.");
            return 0;
        }
        if (c->m->w[w].kind == W_CHANNEL && c->m->w[w].id < CHAT_CHANNELS)
            c->chan_win[c->m->w[w].id] = -1;   /* still joined: opens again on a new line */
        win_close(c->m, w);
        return 0;
    }
    if ((p = word(text, "/lastlog"))) {
        if (!*p) win_print(c->m, 0, A_HI, "/lastlog <text>");
        else lastlog(c, p);
        return 0;
    }
    if ((p = word(text, "/names"))) {
        names(c, p);
        return 0;
    }
    if ((p = word(text, "/whois"))) {
        const char *rest = 0;
        int k = *p ? contact_named(c, p, &rest) : -1;
        if (k < 0 || *rest) win_print(c->m, 0, A_HI, "/whois <contact's name>; /names lists them");
        else whois(c, k, now);
        return 0;
    }
    if ((p = word(text, "/ignore")) || (p = word(text, "/unignore"))) {
        int on = text[1] == 'i', k, i, n = 0;
        const char *rest = 0;
        sbuf s = {{0}, 0};
        if (!*p && on) {                  /* the list */
            s_add(&s, "Ignored:");
            for (i = 0; i < c->ncontacts; i++)
                if (c->contacts[i].ignored && !c->contacts[i].gone) {
                    s_add(&s, n++ ? ", " : " ");
                    s_add(&s, c->contacts[i].name);
                }
            if (!n) s_add(&s, " nobody.");
            say(c, A_TEXT, &s);
            return 0;
        }
        k = *p ? contact_named(c, p, &rest) : -1;
        if (k < 0 || *rest) {
            win_print(c->m, 0, A_HI, on ? "/ignore [name]: hide a contact's lines" : "/unignore <name>");
            return 0;
        }
        c->contacts[k].ignored = (unsigned char)on;
        s_add(&s, c->contacts[k].name);
        s_add(&s, on ? ": ignored; their lines are not shown." : ": shown again.");
        say(c, A_TEXT, &s);
        return 0;
    }
    if (c->phase != CH_READY && c->phase != CH_SYNC) {
        win_print(c->m, 0, A_HI, "Not connected to the radio yet.");
        return 0;
    }
    if ((p = word(text, "/name"))) {
        char utf[MCP_NAME + 1];
        int n = st_utf8_len(p);
        if (!*p || n > MCP_NAME - 1) {
            win_print(c->m, 0, A_HI, "/name needs a name of 1 to 31 bytes.");
            return 0;
        }
        st_to_utf8(utf, MCP_NAME - 1, p);
        return queue_cmd(c, SW_NAME, mcp_set_name(out, utf), now);
    }
    if ((p = word(text, "/radio"))) {
        unsigned long f, bw, sf, cr;
        if ((p = milli(p, &f)) && (p = milli(p, &bw)) && (p = milli(p, &sf)) && (p = milli(p, &cr)) &&
            !*p && f >= 137000UL && f <= 1020000UL && bw >= 7800UL && bw <= 500000UL &&
            !(sf % 1000) && sf >= 5000 && sf <= 12000 && !(cr % 1000) && cr >= 5000 && cr <= 8000)
            return queue_cmd(c, SW_RADIO, mcp_set_radio(out, f, bw, (unsigned char)(sf / 1000),
                                                         (unsigned char)(cr / 1000)), now);
        win_print(c->m, 0, A_HI, "Use /radio <MHz> <kHz> <SF 5-12> <CR 5-8>, e.g. /radio 869.525 62.5 8 8");
        return 0;
    }
    if ((p = word(text, "/power"))) {
        long dbm;
        if ((p = integer(p, &dbm)) && !*p && dbm >= -9 && dbm <= 30)
            return queue_cmd(c, SW_POWER, mcp_set_tx_power(out, (signed char)dbm), now);
        win_print(c->m, 0, A_HI, "/power <dBm>, -9 to the radio's maximum");
        return 0;
    }
    if ((p = word(text, "/advert"))) {
        int flood = word(p, "flood") != 0;
        if (*p && !flood) {
            win_print(c->m, 0, A_HI, "/advert or /advert flood");
            return 0;
        }
        return queue_cmd(c, SW_ADVERT, mcp_send_advert(out, flood), now);
    }
    if ((p = word(text, "/join"))) {
        unsigned char key[32];
        char utf[MCP_NAME + 1];
        int i, slot = -1, max = CHAT_CHANNELS, n;
        if (p[0] != '#' || !p[1] || st_utf8_len(p) > MCP_NAME - 1) {
            win_print(c->m, 0, A_HI, "/join #name: a hashtag channel, up to 31 bytes, e.g. /join #test");
            return 0;
        }
        for (i = 1; p[i]; i++)
            if (p[i] == ' ') {
                win_print(c->m, 0, A_HI, "A channel name has no spaces.");
                return 0;
            }
        for (i = 0; i < CHAT_CHANNELS; i++)
            if (!memcmp(c->chan[i], p, strlen(p) + 1)) {   /* joined already: go there */
                if (c->chan_win[i] > 0) win_show(c->m, c->chan_win[i]);
                return 0;
            }
        if (c->join_slot >= 0) {
            win_print(c->m, 0, A_HI, "Still joining the last channel; try again.");
            return 0;
        }
        if (c->dev.max_channels && c->dev.max_channels < max) max = c->dev.max_channels;
        for (i = 0; i < max && slot < 0; i++)
            if (!c->chan[i][0]) slot = i;
        if (slot < 0) {
            win_print(c->m, 0, A_HI, "The radio has no free channel slot.");
            return 0;
        }
        n = st_to_utf8(utf, MCP_NAME - 1, p);
        utf[n] = 0;
        sha256((const unsigned char *)utf, (unsigned long)n, key);   /* the key of "#name" */
        c->join_slot = (short)slot;
        memcpy(c->join_name, p, strlen(p) + 1);   /* fewer characters than UTF-8 bytes */
        return queue_cmd(c, SW_JOIN, mcp_set_channel(out, (unsigned char)slot, utf, key), now);
    }
    if ((p = word(text, "/forget")) || (p = word(text, "/resetpath"))) {
        int forget = text[1] == 'f', k;
        const char *rest = 0;
        k = *p ? contact_named(c, p, &rest) : -1;
        if (k < 0 || *rest || !c->contacts[k].named) {
            win_print(c->m, 0, A_HI, forget ? "/forget <name>: a contact on the radio's list (/names)"
                                            : "/resetpath <name>: a contact on the radio's list (/names)");
            return 0;
        }
        if (c->op_contact >= 0) {
            win_print(c->m, 0, A_HI, "Still waiting for the radio; try again.");
            return 0;
        }
        c->op_contact = (short)k;
        return queue_cmd(c, forget ? SW_FORGET : SW_RESETPATH,
                         forget ? mcp_remove_contact(out, c->contacts[k].key)
                                : mcp_reset_path(out, c->contacts[k].key), now);
    }
    if ((p = word(text, "/tz"))) {     /* time zone for the Atari's clock */
        sbuf s = {{0}, 0};
        int neg = *p == '-', k = (*p == '-' || *p == '+'), v = 0, n = 0;
        while (p[k] >= '0' && p[k] <= '9' && n < 3) v = v * 10 + (p[k++] - '0'), n++;
        if (!*p) {
            s_add(&s, "Time zone: UTC");
            if (tz_hours(c)) {
                s_add(&s, tz_hours(c) > 0 ? "+" : "-");
                s_num(&s, (unsigned long)(tz_hours(c) < 0 ? -tz_hours(c) : tz_hours(c)));
            }
            s_add(&s, ". /tz <hours from UTC>, e.g. /tz +1");
            say(c, A_TEXT, &s);
            return 0;
        }
        if (!n || p[k] || v > (neg ? 12 : 14) || !c->set) {
            win_print(c->m, 0, A_HI, "/tz <hours from UTC>, -12 to +14, e.g. /tz +1");
            return 0;
        }
        c->set->tz = neg ? -v : v;
        if (c->save && c->save(c->set)) win_print(c->m, 0, A_HI, "Not saved: MESTALK.INF could not be written.");
        if (c->phase >= CH_SYNC) clock_from_radio(c, now, 1);
        else win_print(c->m, 0, A_TEXT, "Time zone saved; the clock is set when the radio answers.");
        return 0;
    }
    if ((p = word(text, "/scope"))) {
        scope_command(c, p, now);
        return 0;
    }
    if (word(text, "/battery")) {
        c->send(out, mcp_get_batt(out));
        return 0;
    }
    if ((p = word(text, "/part"))) {
        int i, slot = -1, w = c->m->cur;
        if (*p) {
            for (i = 0; i < CHAT_CHANNELS && slot < 0; i++)
                if (c->chan[i][0] && !memcmp(c->chan[i], p, strlen(p) + 1)) slot = i;
            if (slot < 0) {
                win_print(c->m, 0, A_HI, "No channel by that name; /list shows them.");
                return 0;
            }
        } else if (c->m->w[w].kind == W_DIRECT) {   /* a chat: just close it */
            win_close(c->m, w);
            return 0;
        } else if (c->m->w[w].kind == W_CHANNEL) {
            slot = c->m->w[w].id;
        } else {
            win_print(c->m, 0, A_HI, "/part in a channel or chat window, or /part #name");
            return 0;
        }
        if (c->part_slot >= 0 || c->join_slot >= 0) {
            win_print(c->m, 0, A_HI, "Still waiting for the radio; try again.");
            return 0;
        }
        {
            static const unsigned char zero[16];
            c->part_slot = (short)slot;
            return queue_cmd(c, SW_PART, mcp_set_channel(out, (unsigned char)slot, "", zero), now);
        }
    }
    if ((p = word(text, "/msg"))) {
        const char *rest = 0;
        int k = *p ? contact_named(c, p, &rest) : -1, w;
        if (k < 0) {
            win_print(c->m, 0, A_HI, *p ? "No contact by that name; /msg <name> [text]" : "/msg <name> [text]");
            return 0;
        }
        w = win_find(c->m, W_DIRECT, (short)k);
        if (w < 0) w = win_open(c->m, W_DIRECT, (short)k, c->contacts[k].name);
        if (w < 0) {
            win_print(c->m, 0, A_HI, "All 20 windows are in use; /part one first.");
            return 0;
        }
        win_show(c->m, w);
        if (*rest) return chat_send(c, w, rest, now, hhmm);
        return 0;
    }
    win_print(c->m, 0, A_HI, "Unknown command; /help lists them.");
    return -1;
}
