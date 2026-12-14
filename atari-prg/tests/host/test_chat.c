/* chat.c: start-up, channels, contacts, and messages into windows, with
 * the radio's frames built here and the commands checked as they go out. */
#include <stdio.h>
#include <string.h>

#include "rt.c"
#include "mcp.c"
#include "chars.c"
#include "sha256.c"
#include "keys.c"
#include "settings.c"
#include "win.c"
#include "chat.c"
#include "check.h"

static unsigned char sent[64][MCP_MAX_WIRE];
static int nsent;
static void fake_send(const unsigned char *b, int n)
{
    if (nsent < 64) memcpy(sent[nsent++], b, n);
}
static int last_cmd(void) { return nsent ? sent[nsent - 1][3] : -1; }

static win_model m;
static chat_t c;
static unsigned char f[256];
static int n;
static unsigned long now = 5000;

static void b(unsigned v) { f[n++] = (unsigned char)v; }
static void u32(unsigned long v) { b(v); b(v >> 8); b(v >> 16); b(v >> 24); }
static void zpad(const char *s, int k) { memset(f + n, 0, k); memcpy(f + n, s, strlen(s)); n += k; }
static void text(const char *s) { memcpy(f + n, s, strlen(s)); n += (int)strlen(s); }

/* Sends frame f[0..n) to chat as wire bytes */
static int radio(void)
{
    unsigned char w[300];
    w[0] = '>'; w[1] = (unsigned char)n; w[2] = (unsigned char)(n >> 8);
    memcpy(w + 3, f, n);
    return chat_feed(&c, w, n + 3, now, "13:37");
}

/* The text of window w's newest line, trailing spaces cut */
static const char *back(int w, int k);
static const char *newest(int w) { return back(w, 0); }

/* the line k lines before the newest */
static const char *back(int w, int k)
{
    static char t[WIN_COLS + 1];
    const win_t *x = &m.w[w];
    int i = (x->head - 1 - k + 2 * WIN_LINES) % WIN_LINES;
    k = WIN_COLS;
    memcpy(t, x->lines[i].ch, WIN_COLS);
    while (k && t[k - 1] == ' ') k--;
    t[k] = 0;
    return t;
}

static const unsigned char anna[6] = {0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6};
static const unsigned char *const anna_key = anna;

static void start_up(void)
{
    win_init(&m);
    nsent = 0;
    chat_init(&c, &m, fake_send, now);
    CHECK(nsent == 1 && last_cmd() == 22 && sent[0][4] == 3);   /* DEVICE_QUERY v3 */

    n = 0; b(MCP_DEVICE_INFO); b(13); b(175); b(3); u32(0);
    zpad("30 Sep 2026", 12); zpad("Heltec V4", 40); zpad("v1.19.0", 20);
    CHECK(radio() == 1 && last_cmd() == 1);                     /* APP_START */
    CHECK(strcmp(newest(0), "Radio: Heltec V4, firmware v1.19.0") == 0);

    n = 0; b(MCP_SELF_INFO); b(1); b(22); b(22); memset(f + n, 7, 32); n += 32;
    u32(0); u32(0); u32(0); u32(869525); u32(62500); b(8); b(8); text("Atari");
    CHECK(radio() == 1 && last_cmd() == 31 && sent[nsent - 1][4] == 0);
    CHECK(strcmp(newest(0), "Node Atari: 869.525 MHz, bandwidth 62.5 kHz, SF8, CR8, 22 dBm") == 0);

    n = 0; b(MCP_PUSH_MSG_WAITING);                             /* early: remembered */
    radio();
    CHECK(c.pending == 1 && last_cmd() == 31);

    n = 0; b(MCP_CHANNEL_INFO); b(0); zpad("Public", 32); n += 16;
    radio();
    CHECK(last_cmd() == 31 && sent[nsent - 1][4] == 1);
    n = 0; b(MCP_CHANNEL_INFO); b(1); zpad("", 32); n += 16;   /* unused slot */
    radio();
    CHECK(last_cmd() == 31 && sent[nsent - 1][4] == 2);
    n = 0; b(MCP_CHANNEL_INFO); b(2); zpad("J\xc3\xb6nk\xc3\xb6ping", 32); n += 16;
    radio();                                                    /* 3 = max_channels */
    CHECK(last_cmd() == 4);                                     /* GET_CONTACTS */
    CHECK(c.nchan == 2 && c.chan_win[0] == 1 && c.chan_win[1] == -1 && c.chan_win[2] == 2);
    CHECK(strcmp(m.w[2].name, "J\x94nk\x94ping") == 0);

    n = 0; b(MCP_CONTACTS_START); u32(1); radio();
    n = 0; b(MCP_CONTACT); memcpy(f + n, anna, 6); memset(f + n + 6, 0, 26); n += 32;
    b(1); b(0); b(0xff); n += 64; zpad("Anna", 32); u32(1); u32(0); u32(0); u32(1);
    radio();
    n = 0; b(MCP_END_OF_CONTACTS); u32(1);
    CHECK(radio() == 1 && last_cmd() == 5);                     /* GET_DEVICE_TIME */
    n = 0; b(MCP_CURR_TIME); u32(1765400000UL);
    radio();
    CHECK(last_cmd() == 10);                                    /* SYNC_NEXT_MESSAGE */
    CHECK(chat_time(&c, now + 400) == 1765400002UL);
    CHECK(strcmp(newest(0), "2 channels, 1 contact.") == 0);
    CHECK(c.ncontacts == 1 && strcmp(c.contacts[0].name, "Anna") == 0);
}

static void test_messages(void)
{
    int w;
    n = 0; b(MCP_CHANNEL_MSG_V3); b(0); b(0); b(0); b(0); b(1); b(0); u32(1765401234);
    text("Kalle: hej p\xc3\xa5 dig");
    CHECK(radio() == 1 && last_cmd() == 10);                    /* and the next sync */
    CHECK(strcmp(newest(1), "13:37 <Kalle> hej p\x86 dig") == 0);
    CHECK(m.w[1].unread == 1);

    n = 0; b(MCP_CONTACT_MSG_V3); b(0); b(0); b(0); memcpy(f + n, anna, 6); n += 6;
    b(0xff); b(0); u32(1); text("hello");
    radio();
    w = win_find(&m, W_DIRECT, 0);
    CHECK(w == 3 && strcmp(m.w[3].name, "Anna") == 0);
    CHECK(strcmp(newest(3), "13:37 <Anna> hello") == 0);

    n = 0; b(MCP_CONTACT_MSG_V3); b(0); b(0); b(0);             /* a stranger */
    b(0xde); b(0xad); b(0xbe); b(0xef); b(0x00); b(0x01);
    b(0xff); b(0); u32(1); text("who am I");
    radio();
    CHECK(c.ncontacts == 2 && strcmp(c.contacts[1].name, "deadbeef0001") == 0);
    CHECK(strcmp(newest(4), "13:37 <deadbeef0001> who am I") == 0);

    n = 0; b(MCP_CHANNEL_MSG_V3); b(0); b(0); b(0); b(2); b(1); b(0); u32(1);
    text("no colon here");
    radio();
    CHECK(strcmp(newest(2), "13:37 no colon here") == 0);

    n = 0; b(MCP_NO_MORE_MESSAGES);
    radio();                          /* the start-up sync covered the early push */
    CHECK(c.phase == CH_READY && c.pending == 0);
    {
        int before = nsent;
        n = 0; b(MCP_PUSH_MSG_WAITING);
        radio();
        CHECK(nsent == before + 1 && last_cmd() == 10);
    }
    CHECK(c.received == 4);
}

static void test_retry(void)
{
    int i, before;
    win_init(&m);
    nsent = 0;
    chat_init(&c, &m, fake_send, now);
    chat_poll(&c, now + CHAT_RETRY - 1);
    CHECK(nsent == 1);
    for (i = 1; i <= 3; i++) chat_poll(&c, now + CHAT_RETRY * i);
    CHECK(nsent == 4 && last_cmd() == 22);
    CHECK(strcmp(newest(0), "The radio does not answer; still trying.") == 0);
    before = nsent;
    n = 0; b(MCP_SELF_INFO);           /* out of turn: ignored */
    radio();
    CHECK(nsent == before && c.phase == CH_QUERY);
}

static void test_reconnect(void)
{
    start_up();                       /* the same model, a second session */
    nsent = 0;
    chat_init(&c, &m, fake_send, now);
    n = 0; b(MCP_DEVICE_INFO); b(13); b(175); b(3); u32(0);
    zpad("30 Sep 2026", 12); zpad("Heltec V4", 40); zpad("v1.19.0", 20);
    radio();
    n = 0; b(MCP_SELF_INFO); b(1); b(22); b(22); memset(f + n, 7, 32); n += 32;
    u32(0); u32(0); u32(0); u32(869525); u32(62500); b(8); b(8); text("Atari");
    radio();
    n = 0; b(MCP_CHANNEL_INFO); b(0); zpad("Public", 32); n += 16;
    radio();
    CHECK(c.chan_win[0] == 1 && win_find(&m, W_CHANNEL, 0) == 1 && m.w[3].kind == W_FREE);
}

static void test_full_windows(void)
{
    int i;
    start_up();
    for (i = 0; i < 19; i++) {         /* strangers fill F4..F20 */
        n = 0; b(MCP_CONTACT_MSG_V3); b(0); b(0); b(0);
        b(i); b(1); b(2); b(3); b(4); b(5); b(0xff); b(0); u32(1); text("x");
        radio();
    }
    /* F2 Public and F3 Jonkoping are taken: strangers 0-16 get F4-F20,
     * 17 and 18 land in the control window */
    CHECK(strcmp(newest(19), "13:37 <100102030405> x") == 0);
    CHECK(strcmp(newest(0), "13:37 <120102030405> x") == 0);
}

/* The text of a line's right edge: its mark */
static const char *mark_of(int w)
{
    static char t[WIN_MARK + 1];
    const win_t *x = &m.w[w];
    int i = x->head - 1, k = 0, j;
    if (i < 0) i += WIN_LINES;
    for (j = WIN_COLS - WIN_MARK; j < WIN_COLS; j++)
        if (x->lines[i].ch[j] != ' ') t[k++] = (char)x->lines[i].ch[j];
    t[k] = 0;
    return t;
}

static void test_send(void)
{
    int pub = 1, anna, before;
    const unsigned char *cmd;
    start_up();
    n = 0; b(MCP_NO_MORE_MESSAGES); radio();
    CHECK(c.phase == CH_READY);

    CHECK(chat_limit(&c, pub) == 160 - 7);                      /* "Atari: " */
    CHECK(chat_send(&c, pub, "hej p\x86 er", now, "13:40") == 0);
    cmd = sent[nsent - 1];
    CHECK(cmd[3] == 3 && cmd[4] == 0 && cmd[5] == 0);           /* channel 0 */
    CHECK(le32(cmd + 6) == 1765400000UL);                       /* the radio's time */
    CHECK(cmd[1] == 7 + 10 && !memcmp(cmd + 10, "hej p\xc3\xa5 er", 10));
    CHECK(strncmp(newest(pub), "13:40 <Atari> hej p\x86 er", 23) == 0);
    CHECK(strcmp(mark_of(pub), "[...]") == 0);
    n = 0; b(MCP_OK);
    CHECK(radio() == 1 && strcmp(mark_of(pub), "[sent]") == 0);

    anna = win_open(&m, W_DIRECT, 0, "Anna");                   /* contact slot 0 */
    CHECK(chat_send(&c, anna, "hello", now, "13:41") == 0);
    cmd = sent[nsent - 1];
    CHECK(cmd[3] == 2 && cmd[4] == 0 && cmd[5] == 0 && !memcmp(cmd + 10, anna_key, 6));
    CHECK(cmd[1] == 13 + 5 && !memcmp(cmd + 16, "hello", 5));
    n = 0; b(MCP_SENT); b(1); u32(0xabcd); u32(5000);            /* 5 s */
    radio();
    CHECK(strcmp(mark_of(anna), "[sent]") == 0);
    n = 0; b(MCP_PUSH_SEND_CONFIRMED); u32(0x9999); u32(1);    /* someone else's */
    CHECK(radio() == 0);
    n = 0; b(MCP_PUSH_SEND_CONFIRMED); u32(0xabcd); u32(800);
    CHECK(radio() == 1 && strcmp(mark_of(anna), "[delivered]") == 0 && c.delivered == 1);
    n = 0; b(MCP_PUSH_SEND_CONFIRMED); u32(0xabcd); u32(800);  /* repeated ACK */
    CHECK(radio() == 0);

    CHECK(chat_send(&c, anna, "anyone?", now, "13:42") == 0);  /* no delivery */
    n = 0; b(MCP_SENT); b(0); u32(0xabce); u32(5000);
    radio();
    CHECK(chat_poll(&c, now + 1000 + CHAT_RETRY - 1) == 0);
    CHECK(chat_poll(&c, now + 1000 + CHAT_RETRY) == 1 && strcmp(mark_of(anna), "[failed]") == 0);

    CHECK(chat_send(&c, 2, "x", now, "13:43") == 0);           /* channel 2 */
    n = 0; b(MCP_ERR); b(MCP_E_NOT_FOUND);
    radio();
    CHECK(strcmp(mark_of(2), "[failed]") == 0);

    before = nsent;                                             /* refusals */
    CHECK(chat_send(&c, 0, "hi", now, "13:44") == -1);
    CHECK(strncmp(newest(0), "Talk in a channel", 17) == 0);
    {
        char big[200];
        memset(big, 'a', 154);
        big[154] = 0;
        CHECK(chat_send(&c, pub, big, now, "13:44") == -1);
        CHECK(strcmp(newest(pub), "Too long by 1 bytes; not sent.") == 0);
        big[153] = 0;
        CHECK(chat_send(&c, pub, big, now, "13:44") == 0);     /* 153 fits */
        CHECK(strcmp(newest(pub), "-- [...]") != 0);
    }
    CHECK(nsent == before + 1);
}

static void test_commands(void)
{
    const unsigned char *cmd;
    int before;
    start_up();
    n = 0; b(MCP_NO_MORE_MESSAGES); radio();
    CHECK(strcmp(m.panel[0], "Link: ?, connected") == 0);
    CHECK(strcmp(m.panel[1], "Radio: Heltec V4, firmware v1.19.0") == 0);
    CHECK(strcmp(m.panel[2], "Node: Atari, key 070707070707") == 0);
    CHECK(strcmp(m.panel[3], "Settings: 869.525 MHz, bandwidth 62.5 kHz, SF8, CR8, 22 dBm") == 0);

    CHECK(chat_command(&c, "/radio 868 250 11 5", now, "13:37") == 0);
    cmd = sent[nsent - 1];
    CHECK(cmd[3] == 11 && le32(cmd + 4) == 868000UL && le32(cmd + 8) == 250000UL && cmd[12] == 11 && cmd[13] == 5);
    CHECK(strcmp(newest(0), "/radio 868 250 11 5") == 0);     /* echoed */
    CHECK(chat_command(&c, "/name Mega STE \x94", now, "13:37") == 0);
    cmd = sent[nsent - 1];
    CHECK(cmd[3] == 8 && cmd[1] == 1 + 11 && !memcmp(cmd + 4, "Mega STE \xc3\xb6", 11));
    CHECK(chat_command(&c, "/power -2", now, "13:37") == 0);
    CHECK(last_cmd() == 12 && sent[nsent - 1][4] == 0xfe);
    CHECK(chat_command(&c, "/advert flood", now, "13:37") == 0);
    CHECK(last_cmd() == 7 && sent[nsent - 1][4] == 1);

    before = nsent;
    n = 0; b(MCP_OK); radio();                                  /* /radio */
    CHECK(nsent == before + 1 && last_cmd() == 1);              /* APP_START: re-read */
    CHECK(strcmp(newest(0), "/radio: done.") == 0);
    n = 0; b(MCP_SELF_INFO); b(1); b(10); b(22); memset(f + n, 7, 32); n += 32;
    u32(0); u32(0); u32(0); u32(868000); u32(250000); b(11); b(5); text("Mega STE \xc3\xb6");
    CHECK(radio() == 1);
    CHECK(strcmp(m.panel[2], "Node: Mega STE \x94, key 070707070707") == 0);
    CHECK(strcmp(m.panel[3], "Settings: 868 MHz, bandwidth 250 kHz, SF11, CR5, 10 dBm") == 0);
    n = 0; b(MCP_OK); radio();                                  /* /name */
    n = 0; b(MCP_ERR); b(MCP_E_ILLEGAL_ARG); radio();            /* /power */
    CHECK(strcmp(newest(0), "/power: the radio refused it or did not answer.") == 0);
    n = 0; b(MCP_OK); radio();                                  /* /advert: no re-read */
    CHECK(strcmp(newest(0), "/advert: done.") == 0 && last_cmd() == 1);

    before = nsent;                                             /* refused here */
    CHECK(chat_command(&c, "/radio 868", now, "13:37") == 0);
    CHECK(strcmp(newest(0), "Use /radio <MHz> <kHz> <SF 5-12> <CR 5-8>, e.g. /radio 869.525 62.5 8 8") == 0);
    CHECK(chat_command(&c, "/radio 2400 250 11 5", now, "13:37") == 0);
    CHECK(chat_command(&c, "/radio 868 250 13 5", now, "13:37") == 0);
    CHECK(chat_command(&c, "/power 99", now, "13:37") == 0);
    CHECK(chat_command(&c, "/power x", now, "13:37") == 0);
    CHECK(chat_command(&c, "/name", now, "13:37") == 0);
    CHECK(chat_command(&c, "/advert now", now, "13:37") == 0);
    CHECK(chat_command(&c, "/namez x", now, "13:37") == -1);
    CHECK(strcmp(newest(0), "Unknown command; /help lists them.") == 0);
    CHECK(nsent == before);
    CHECK(chat_command(&c, "/help", now, "13:37") == 0 && strncmp(newest(0), "  /quit", 7) == 0);

    CHECK(chat_command(&c, "/advert", now, "13:37") == 0);               /* no answer */
    CHECK(chat_poll(&c, now + 2 * CHAT_RETRY) == 1);
    CHECK(strcmp(newest(0), "/advert: the radio refused it or did not answer.") == 0);
}

/* A byte lost mid-frame: the reader waits for one more byte. Without a
 * resync the next frame's first byte completes the torn one and the rest of
 * that frame is lost too. 100 ms of silence (CHAT_GAP) drops the torn one. */
static void test_lost_byte(void)
{
    unsigned char w[300];
    n = 0; b(MCP_CHANNEL_MSG_V3); b(0); b(0); b(0); b(0); b(1); b(0); u32(1);
    text("Kalle: torn");
    w[0] = '>'; w[1] = (unsigned char)n; w[2] = 0;
    memcpy(w + 3, f, n);
    memmove(w + 10, w + 11, n + 3 - 11);                       /* one byte lost */
    CHECK(chat_feed(&c, w, n + 2, now, "13:37") == 0);
    CHECK(chat_poll(&c, now + CHAT_GAP - 1) == 0 && c.rd.torn == 0);   /* bytes may still come */
    chat_poll(&c, now + CHAT_GAP);
    CHECK(c.rd.torn == 1 && c.rd.state == 0);

    now += CHAT_GAP;
    n = 0; b(MCP_CHANNEL_MSG_V3); b(0); b(0); b(0); b(0); b(1); b(0); u32(1);
    text("Kalle: whole");
    CHECK(radio() == 1);
    CHECK(strcmp(newest(1), "13:37 <Kalle> whole") == 0);
    CHECK(c.rd.torn == 1 && c.rd.oversize == 0);
}

static void test_join(void)
{
    static const unsigned char key[16] = {0xbc, 0xc3, 0xf9, 0xde, 0x35, 0xb3, 0x3e, 0x3f,
                                          0x51, 0x5f, 0x21, 0xfd, 0x7b, 0xbf, 0x0d, 0x82};
    const unsigned char *cmd;
    int before;
    start_up();
    n = 0; b(MCP_NO_MORE_MESSAGES); radio();
    CHECK(chat_command(&c, "/join #test-se-jkp", now, "13:37") == 0);
    cmd = sent[nsent - 1];
    CHECK(cmd[1] == 50 && cmd[3] == 32 && cmd[4] == 1);        /* SET_CHANNEL, free slot 1 */
    CHECK(!memcmp(cmd + 5, "#test-se-jkp", 13) && cmd[5 + 31] == 0);
    CHECK(!memcmp(cmd + 5 + 32, key, 16));                      /* sha256("#test-se-jkp")[0:16] */
    CHECK(c.chan_win[1] == -1);                                 /* not before the OK */
    n = 0; b(MCP_OK); radio();
    CHECK(strcmp(newest(0), "/join: done.") == 0);
    CHECK(c.nchan == 3 && c.chan_win[1] > 0 && m.cur == c.chan_win[1]);
    CHECK(strcmp(m.w[c.chan_win[1]].name, "#test-se-jkp") == 0);

    before = nsent;
    win_show(&m, 0);
    CHECK(chat_command(&c, "/join #test-se-jkp", now, "13:37") == 0);   /* joined: just go there */
    CHECK(nsent == before && m.cur == c.chan_win[1]);
    CHECK(chat_command(&c, "/join #more", now, "13:37") == 0);           /* 3 of 3 slots used */
    CHECK(strcmp(newest(0), "The radio has no free channel slot.") == 0);
    CHECK(chat_command(&c, "/join test", now, "13:37") == 0);
    CHECK(chat_command(&c, "/join #a b", now, "13:37") == 0);
    CHECK(chat_command(&c, "/join #", now, "13:37") == 0);
    CHECK(chat_command(&c, "/join #abcdefghijabcdefghijabcdefghijk", now, "13:37") == 0);   /* 32 bytes */
    CHECK(nsent == before);

    win_show(&m, 0);
    CHECK(chat_command(&c, "/list", now, "13:37") == 0);
    CHECK(strcmp(newest(0), "F4   #test-se-jkp  (channel)") == 0);
    CHECK(strcmp(back(0, 1), "F3   J\x94nk\x94ping  (channel)") == 0);
    CHECK(strcmp(back(0, 2), "F2   Public  (channel)") == 0);
    CHECK(strcmp(back(0, 3), "F1   control") == 0);
    before = nsent;                                             /* /msg: a chat, then a line */
    CHECK(chat_command(&c, "/msg anna", now, "13:37") == 0);
    CHECK(nsent == before && m.w[m.cur].kind == W_DIRECT && strcmp(m.w[m.cur].name, "Anna") == 0);
    win_show(&m, 0);
    CHECK(chat_command(&c, "/msg Anna hej hej", now, "13:37") == 0);
    CHECK(nsent == before + 1 && last_cmd() == 2 && !memcmp(sent[nsent - 1] + 16, "hej hej", 7));
    CHECK(m.w[m.cur].kind == W_DIRECT);
    CHECK(chat_command(&c, "/msg Annabel hi", now, "13:37") == 0);   /* no such contact */
    CHECK(strcmp(newest(0), "No contact by that name; /msg <name> [text]") == 0);
    CHECK(chat_command(&c, "/part", now, "13:37") == 0);       /* in Anna's window: closes it */
    CHECK(m.cur == 0 && win_find(&m, W_DIRECT, 0) == -1 && nsent == before + 1);

    win_show(&m, c.chan_win[1]);                                /* /part in #test-se-jkp */
    CHECK(chat_command(&c, "/part", now, "13:37") == 0);
    cmd = sent[nsent - 1];
    CHECK(cmd[3] == 32 && cmd[4] == 1 && cmd[5] == 0 && cmd[5 + 32] == 0 && cmd[5 + 47] == 0);
    CHECK(c.chan_win[1] > 0);                                   /* not before the OK */
    n = 0; b(MCP_SENT); b(0); u32(1); u32(5000); radio();       /* the /msg line's answer */
    n = 0; b(MCP_OK); radio();
    CHECK(strcmp(newest(0), "/part: done.") == 0);
    CHECK(c.chan_win[1] == -1 && c.chan[1][0] == 0 && c.nchan == 2 && m.cur == 0);
    CHECK(chat_command(&c, "/part #nope", now, "13:37") == 0);
    CHECK(strcmp(newest(0), "No channel by that name; /list shows them.") == 0);
    CHECK(chat_command(&c, "/part", now, "13:37") == 0);       /* in F1 */
    CHECK(strcmp(newest(0), "/part in a channel or chat window, or /part #name") == 0);

    start_up();                                                 /* refused: slot stays free */
    n = 0; b(MCP_NO_MORE_MESSAGES); radio();
    CHECK(chat_command(&c, "/join #x", now, "13:37") == 0);
    n = 0; b(MCP_ERR); b(MCP_E_ILLEGAL_ARG); radio();
    CHECK(c.join_slot == -1 && c.chan_win[1] == -1 && c.nchan == 2);
}

static void bytes6(const unsigned char *k) { memcpy(f + n, k, 6); n += 6; }

static void test_irc(void)
{
    const unsigned char *cmd;
    int before, anna;
    start_up();
    n = 0; b(MCP_NO_MORE_MESSAGES); radio();
    CHECK(c.contacts[0].type == 1 && c.contacts[0].path_len == -1 && c.contacts[0].key[0] == 0xa1);

    before = nsent;
    CHECK(chat_command(&c, "/nick Erik", now, "13:37") == 0);  /* = /name */
    CHECK(last_cmd() == 8 && !memcmp(sent[nsent - 1] + 4, "Erik", 4));
    n = 0; b(MCP_OK); radio();
    CHECK(chat_command(&c, "/query anna", now, "13:37") == 0);  /* = /msg, no line */
    anna = m.cur;
    CHECK(m.w[anna].kind == W_DIRECT && nsent == before + 2);   /* + APP_START re-read */
    CHECK(chat_command(&c, "/win 1", now, "13:37") == 0 && m.cur == 0);
    CHECK(chat_command(&c, "/win next", now, "13:37") == 0 && m.cur == 1);
    CHECK(chat_command(&c, "/win prev", now, "13:37") == 0 && m.cur == 0);
    CHECK(chat_command(&c, "/win prev", now, "13:37") == 0 && m.cur == anna);   /* wraps */
    CHECK(chat_command(&c, "/win 15", now, "13:37") == 0 && m.cur == anna);     /* not open */
    win_key(&m, SC_ALT1 + 1, 0);                                /* Alt+2 */
    CHECK(m.cur == 1);

    win_msg(&m, 1, "13:00", "Kalle", "hej Anna");               /* /lastlog, /clear in Public */
    win_msg(&m, 1, "13:01", "Bertil", "nej");
    win_msg(&m, 1, "13:02", "Kalle", "ANNA?");
    CHECK(chat_command(&c, "/lastlog anna", now, "13:37") == 0);
    CHECK(strcmp(back(1, 2), "-- lastlog: 2 lines") == 0);
    CHECK(strcmp(back(1, 1), "13:00 <Kalle> hej Anna") == 0 && strcmp(newest(1), "13:02 <Kalle> ANNA?") == 0);
    CHECK(chat_command(&c, "/clear", now, "13:37") == 0 && m.w[1].count == 0);
    CHECK(chat_command(&c, "/close", now, "13:37") == 0);       /* Public: still joined */
    CHECK(m.cur == 0 && c.chan_win[0] == -1 && c.chan[0][0]);
    n = 0; b(MCP_CHANNEL_MSG_V3); b(0); b(0); b(0); b(0); b(1); b(0); u32(1); text("Kalle: igen");
    radio();
    CHECK(c.chan_win[0] > 0 && strcmp(newest(c.chan_win[0]), "13:37 <Kalle> igen") == 0);
    CHECK(chat_command(&c, "/close", now, "13:37") == 0);       /* in F1 */
    CHECK(strcmp(newest(0), "F1 stays open; /quit ends the program.") == 0);

    CHECK(chat_command(&c, "/whois anna", now, "13:37") == 0);
    CHECK(strcmp(back(0, 2), "Anna: chat node, key a1a2a3a4a5a6") == 0);
    CHECK(strcmp(back(0, 1), "  Route: no route known (sends flood)") == 0);
    CHECK(strcmp(newest(0), "  Last advert: 20432 days ago") == 0);   /* advert time 1 */
    CHECK(chat_command(&c, "/who", now, "13:37") == 0);         /* = /names */
    CHECK(strcmp(back(0, 1), "Anna [-]") == 0);
    CHECK(strncmp(newest(0), "1 contact. [hops]", 17) == 0);

    CHECK(chat_command(&c, "/ignore Anna", now, "13:37") == 0);
    n = 0; b(MCP_CONTACT_MSG_V3); b(0); b(0); b(0); bytes6(anna_key); b(0xff); b(0); u32(1); text("psst");
    before = (int)c.received;
    radio();
    CHECK((int)c.received == before);                          /* hidden */
    CHECK(chat_command(&c, "/ignore", now, "13:37") == 0 && strcmp(newest(0), "Ignored: Anna") == 0);
    CHECK(chat_command(&c, "/unignore anna", now, "13:37") == 0 && !c.contacts[0].ignored);

    CHECK(chat_command(&c, "/resetpath Anna", now, "13:37") == 0);
    cmd = sent[nsent - 1];
    CHECK(cmd[3] == 13 && cmd[1] == 33 && cmd[4] == 0xa1);
    c.contacts[0].path_len = 2;
    n = 0; b(MCP_OK); radio();
    CHECK(c.contacts[0].path_len == -1 && strcmp(newest(0), "/resetpath: done.") == 0);
    CHECK(chat_command(&c, "/forget Anna", now, "13:37") == 0);
    CHECK(last_cmd() == 15);
    n = 0; b(MCP_OK); radio();
    CHECK(c.contacts[0].gone && win_find(&m, W_DIRECT, 0) == -1);
    CHECK(chat_command(&c, "/msg Anna hi", now, "13:37") == 0);
    CHECK(strcmp(newest(0), "No contact by that name; /msg <name> [text]") == 0);

    CHECK(chat_command(&c, "/battery", now, "13:37") == 0 && last_cmd() == 20);
    n = 0; b(MCP_BATT); b(4120 & 255); b(4120 >> 8); u32(48); u32(1408); radio();
    CHECK(strcmp(newest(0), "Battery 4.12 V, storage 48 of 1408 KB used.") == 0);
}

static void test_keepalive(void)
{
    unsigned long t;
    int before;
    start_up();
    n = 0; b(MCP_NO_MORE_MESSAGES); radio();                    /* ready at now */
    before = nsent;
    CHECK(chat_poll(&c, now + CHAT_IDLE - 1) == 0 && nsent == before);   /* quiet, not yet */
    t = now + CHAT_IDLE;
    chat_poll(&c, t);
    CHECK(nsent == before + 1 && last_cmd() == 5);              /* GET_DEVICE_TIME */
    now = t + 10;
    n = 0; b(MCP_CURR_TIME); u32(1765400100UL); radio();        /* answered */
    chat_poll(&c, now);
    CHECK(c.probe_at == 0 && c.probes == 0 && chat_time(&c, now) == 1765400100UL);
    CHECK(chat_poll(&c, now + CHAT_RETRY + 1) == 0);            /* no loss: the clock came */

    t = now + CHAT_IDLE;                                        /* now the cable is pulled */
    chat_poll(&c, t);
    CHECK(last_cmd() == 5);
    before = nsent;
    chat_poll(&c, t + CHAT_RETRY);                              /* first miss: ask again */
    CHECK(nsent == before + 1 && last_cmd() == 5 && c.phase == CH_READY);
    CHECK(chat_poll(&c, t + 2 * CHAT_RETRY) == 1);             /* second miss: lost */
    CHECK(strcmp(newest(0), "Lost the radio: it stopped answering. Looking for it again.") == 0);
    CHECK(c.phase == CH_QUERY && last_cmd() == 22 && chat_lost(&c));
    now = 5000;
}

static settings_t set;
static int saves;
static int fake_save(const settings_t *s) { (void)s; saves++; return 0; }

static int clk[6], clk_calls;
static void fake_clock(int y, int mo, int d, int h, int mi, int s)
{
    clk[0] = y; clk[1] = mo; clk[2] = d; clk[3] = h; clk[4] = mi; clk[5] = s;
    clk_calls++;
}

static void test_clock(void)
{
    int y, mo, d, h, mi, s;
    chat_civil(0, &y, &mo, &d, &h, &mi, &s);
    CHECK(y == 1970 && mo == 1 && d == 1 && h == 0 && mi == 0 && s == 0);
    chat_civil(1765715400UL, &y, &mo, &d, &h, &mi, &s);         /* 2025-12-14 12:30:00 UTC */
    CHECK(y == 2025 && mo == 12 && d == 14 && h == 12 && mi == 30 && s == 0);
    chat_civil(1709208000UL, &y, &mo, &d, &h, &mi, &s);         /* 2024-02-29 12:00 */
    CHECK(y == 2024 && mo == 2 && d == 29 && h == 12);
    chat_civil(1798761599UL, &y, &mo, &d, &h, &mi, &s);         /* 2026-12-31 23:59:59 */
    CHECK(y == 2026 && mo == 12 && d == 31 && h == 23 && mi == 59 && s == 59);

    /* a radio clock before 2026 is not set: the Atari's is left alone */
    settings_default(&set);
    c.set = &set; c.save = fake_save; c.set_clock = fake_clock; c.clock_done = 0;
    clk_calls = 0;
    start_up();                                                 /* its clock: 1765400000, 2025 */
    CHECK(clk_calls == 0 && c.clock_done == 1);

    /* a set radio clock, UTC+1: 2026-12-14 12:30:00 UTC -> 13:30 local */
    c.clock_done = 0;
    set.tz = 1;
    c.phase = CH_TIME;
    n = 0; b(MCP_CURR_TIME); u32(1797251400UL); radio();
    CHECK(clk_calls == 1 && clk[0] == 2026 && clk[1] == 12 && clk[2] == 14 && clk[3] == 13 && clk[4] == 30);
    CHECK(strcmp(newest(0), "Clock set from the radio: 2026-12-14 13:30, UTC+1 (/tz).") == 0);
    c.phase = CH_TIME;                                          /* once a run only */
    n = 0; b(MCP_CURR_TIME); u32(1797251400UL); radio();
    CHECK(clk_calls == 1);

    c.phase = CH_READY;                                         /* /tz sets it again */
    CHECK(chat_command(&c, "/tz -5", now, "13:37") == 0);
    CHECK(set.tz == -5 && clk_calls == 2 && clk[3] == 7);
    CHECK(chat_command(&c, "/tz", now, "13:37") == 0);
    CHECK(strncmp(newest(0), "Time zone: UTC-5.", 17) == 0);
    CHECK(chat_command(&c, "/tz +15", now, "13:37") == 0);      /* out of range */
    CHECK(set.tz == -5 && strncmp(newest(0), "/tz <hours", 10) == 0);
    c.set = 0; c.save = 0; c.set_clock = 0;
}

static void test_scope(void)
{
    static unsigned char jkp[32];
    const unsigned char *cmd;
    int before;
    settings_default(&set);
    c.set = &set;
    c.save = fake_save;
    start_up();
    CHECK(c.set == &set);                                       /* kept across chat_init */
    n = 0; b(MCP_NO_MORE_MESSAGES); radio();
    CHECK(last_cmd() == 64);                                    /* GET_DEFAULT_FLOOD_SCOPE, once */
    n = 0; b(28); radio();                                      /* none */
    CHECK(c.scope[0] == 0);
    sha256((const unsigned char *)"#se-jkp", 7, jkp);

    CHECK(chat_command(&c, "/scope se-jkp", now, "13:37") == 0);   /* F1: the radio's */
    cmd = sent[nsent - 1];
    CHECK(cmd[3] == 63 && cmd[1] == 48 && !memcmp(cmd + 4, "se-jkp", 7) && !memcmp(cmd + 4 + 31, jkp, 16));
    n = 0; b(MCP_OK); radio();
    CHECK(strcmp(c.scope, "se-jkp") == 0 && strstr(m.panel[3], ", scope se-jkp"));
    CHECK(chat_command(&c, "/scope none", now, "13:37") == 0);
    CHECK(last_cmd() == 63 && sent[nsent - 1][1] == 1);
    n = 0; b(MCP_OK); radio();
    CHECK(c.scope[0] == 0);
    n = 0; b(28); zpad("se", 31); n += 16; radio();             /* the radio says */
    CHECK(strcmp(c.scope, "se") == 0);

    win_show(&m, c.chan_win[0]);                                /* Public: its own */
    CHECK(chat_command(&c, "/scope #se-jkp", now, "13:37") == 0);
    CHECK(strcmp(settings_scope(&set, "Public"), "se-jkp") == 0 && saves == 1);
    before = nsent;
    CHECK(chat_send(&c, c.chan_win[0], "hej", now, "13:40") == 0);
    CHECK(nsent == before + 3);                                 /* scope, line, back */
    CHECK(sent[before][3] == 54 && sent[before][4] == 0 && !memcmp(sent[before] + 5, jkp, 16));
    CHECK(sent[before + 1][3] == 3);
    CHECK(sent[before + 2][3] == 54 && sent[before + 2][1] == 2);
    n = 0; b(MCP_OK); radio();
    n = 0; b(MCP_OK); radio();                                  /* the line */
    CHECK(strcmp(mark_of(c.chan_win[0]), "[sent]") == 0);
    n = 0; b(MCP_OK); radio();
    CHECK(chat_command(&c, "/scope", now, "13:37") == 0);
    CHECK(strcmp(newest(c.chan_win[0]), "Public: scope se-jkp.") == 0);
    CHECK(chat_command(&c, "/scope none", now, "13:37") == 0);
    CHECK(settings_scope(&set, "Public") == 0);
    before = nsent;
    CHECK(chat_send(&c, c.chan_win[0], "hej", now, "13:41") == 0 && nsent == before + 1);
    n = 0; b(MCP_OK); radio();
    CHECK(chat_command(&c, "/scope a b", now, "13:37") == 0);  /* not a region */
    CHECK(strncmp(newest(c.chan_win[0]), "/scope <region>", 15) == 0);
    c.set = 0;
    c.save = 0;
}

int main(void)
{
    start_up();
    test_messages();
    test_lost_byte();
    test_send();
    test_commands();
    test_retry();
    test_reconnect();
    test_full_windows();
    test_join();
    test_irc();
    test_keepalive();
    test_scope();
    test_clock();
    return CHECK_DONE();
}
