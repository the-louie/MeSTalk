/* The session with the radio: start-up, channels, contacts, and incoming
 * messages into their windows. Pure (host-tested): bytes go out through a
 * function given at init, the clock and the time of day are passed in.
 *
 * Start-up, one request at a time: DEVICE_QUERY (protocol 3), APP_START,
 * GET_CHANNEL 0, 1, ... until ERR or the radio's channel count (slots with
 * an empty name get no window); GET_CONTACTS; GET_DEVICE_TIME; then
 * SYNC_NEXT_MESSAGE until NO_MORE_MESSAGES. Later, each MSG_WAITING push
 * starts another sync. A request unanswered for 5 s is sent again.
 *
 * Sending (chat_send): a channel line goes out as SEND_CHANNEL_TXT_MSG and
 * is marked [sent] on OK or [failed] on ERR; a direct line goes out as
 * SEND_TXT_MSG, is marked [sent] on SENT, [delivered] on the SEND_CONFIRMED
 * with SENT's ack code, or [failed] when SENT's timeout (plus 5 s) passes.
 * The radio answers in order, so OK, ERR and SENT go to the oldest send
 * still waiting for one. */
#ifndef CHAT_H
#define CHAT_H

#include "mcp.h"
#include "win.h"

#define CHAT_CHANNELS 40      /* MAX_GROUP_CHANNELS in stock builds */
#define CHAT_CONTACTS 350     /* MAX_CONTACTS in stock builds; others show as key prefix */
#define CHAT_RETRY 1000L      /* 200 Hz ticks: 5 s */
#define CHAT_SENDS 8          /* lines waiting for an answer or a delivery */
#define CHAT_CLOCK_MIN 1767225600UL   /* 2026-01-01 UTC: an earlier radio clock is not set */
#define CHAT_TEXT 160         /* MAX_TEXT_LEN, UTF-8 bytes */
#define CHAT_BOOT 64          /* stray bytes in a session that mean the radio restarted */
#define CHAT_IDLE 3000L       /* 200 Hz ticks: 15 s of silence when ready, then ask for the clock */
#define CHAT_PROBES 2         /* clock questions unanswered for CHAT_RETRY each: the radio is gone */
#define CHAT_GAP 20L          /* 200 Hz ticks: 100 ms of silence mid-frame drops it */

enum { CH_QUERY, CH_START, CH_CHANNELS, CH_CONTACTS, CH_TIME, CH_SYNC, CH_READY };
enum { SD_FREE, SD_ANSWER, SD_ACK };

/* What a send is: a typed line, or a settings command from F1 */
enum { SW_LINE, SW_NAME, SW_RADIO, SW_POWER, SW_ADVERT, SW_JOIN, SW_PART, SW_FORGET, SW_RESETPATH, SW_SCOPE, SW_QUIET };

typedef struct {
    short state;              /* SD_ANSWER: OK/ERR/SENT due; SD_ACK: delivery due */
    short what;               /* SW_* */
    short win;
    unsigned long serial;     /* the line, for win_mark() */
    unsigned long seq;        /* send order */
    unsigned long ack;
    unsigned long deadline;   /* 200 Hz ticks */
} chat_send_t;

typedef struct {
    unsigned char prefix[MCP_PREFIX];
    char name[MCP_NAME + 1];
    unsigned char named;     /* 0: only the key prefix is known */
    unsigned char gone;      /* /forget: removed from the radio */
    unsigned char ignored;   /* /ignore: lines hidden */
    unsigned char type;      /* 1 chat, 2 repeater, 3 room, 4 sensor; 0 not known */
    signed char path_len;    /* -1: no route known (sends flood) */
    unsigned char key[MCP_PUB_KEY];   /* whole key: named contacts only */
    unsigned long last_advert;
    long lat, lon;           /* degrees x 1e6; 0 0: none */
} chat_contact;

typedef struct {
    win_model *m;
    void (*send)(const unsigned char *buf, int n);
    mcp_reader rd;
    mcp_event ev;
    short phase;
    short chan_next;          /* next GET_CHANNEL index */
    short pending;            /* MSG_WAITING seen while busy */
    unsigned long sent_at;    /* when the request in flight went out */
    unsigned long rx_at;      /* when bytes were last fed */
    short retries;
    mcp_device_info dev;
    mcp_self_info self;
    short nchan;
    short join_slot;          /* /join waiting for the radio's OK, or -1 */
    char join_name[MCP_NAME + 1];   /* its name, Atari characters */
    short part_slot;          /* /part waiting for the radio's OK, or -1 */
    unsigned long probe_at;   /* keep-alive question out since, or 0 */
    short probes;             /* unanswered in a row */
    char scope[MCP_NAME];     /* the radio's default flood scope, "" none */
    char scope_next[MCP_NAME];   /* /scope waiting for the OK */
    unsigned char scope_asked;   /* GET_DEFAULT_FLOOD_SCOPE sent this session */
    struct settings_s *set;   /* MESTALK.INF: per-channel scopes; 0 in tests without */
    int (*save)(const struct settings_s *);   /* writes it; 0 if fine */
    /* Sets the Atari's clock to local time (year, month, day, hour, minute,
     * second); 0 in tests without. Called once a run, when the radio's clock
     * is plausible, and again after /tz. */
    void (*set_clock)(int, int, int, int, int, int);
    unsigned char clock_done;    /* set_clock done this run (kept across chat_init) */
    short op_contact;         /* /forget or /resetpath waiting, or -1 */
    char chan[CHAT_CHANNELS][MCP_NAME + 1];   /* "" for an unused slot */
    short chan_win[CHAT_CHANNELS];            /* window, or -1 */
    short ncontacts;
    chat_contact contacts[CHAT_CONTACTS];
    unsigned long received;   /* messages delivered to windows */
    unsigned long epoch, epoch_tick;   /* the radio's clock, and when read */
    unsigned long seq;
    chat_send_t sends[CHAT_SENDS];
    unsigned long delivered;  /* direct lines confirmed */
    const char *link;         /* for F1's panel, e.g. "Modem 1, 19200 baud" */
    unsigned long skip_seen;  /* rd.skipped when the session last started */
    short restarts;           /* sessions started again after a radio reset */
    unsigned long heard;      /* packets the radio heard (LOG_RX_DATA pushes) */
    unsigned long adverts;    /* adverts heard (ADVERT, NEW_ADVERT) */
    short full_said;          /* "contact list full" shown once */
} chat_t;

/* 1 when DEVICE_QUERY has gone unanswered for CHAT_RETRY: the caller may look
 * for the radio on the other port (port_find) and call chat_init again. */
int chat_lost(const chat_t *c);

/* Set c->link first (F1 shows it); init keeps it. */
void chat_init(chat_t *c, win_model *m, void (*send)(const unsigned char *, int),
               unsigned long now);
/* Feeds received bytes. Returns 1 when the windows changed. hhmm is the
 * time of day shown with new messages. */
int chat_feed(chat_t *c, const unsigned char *buf, int n, unsigned long now, const char *hhmm);
/* Resends a request that went unanswered, and drops a frame left partial
 * for CHAT_GAP (a lost byte); call after reading all waiting bytes. Returns
 * 1 when it wrote to the control window. */
int chat_poll(chat_t *c, unsigned long now);

/* Sends the typed line (Atari set) to window w's channel or contact and
 * shows it there with the node's name. Returns 0, or -1 (with the reason in
 * the window) when the session is not ready, w is the control window, the
 * line is over the limit, or too many sends wait. */
int chat_send(chat_t *c, int w, const char *text, unsigned long now, const char *hhmm);
/* The longest line for window w in UTF-8 bytes: 160, less "name: " in a
 * channel (the radio puts the node's name in front). */
int chat_limit(const chat_t *c, int w);
/* The radio's clock now, in seconds since 1970 (0 before it was read). */
unsigned long chat_time(const chat_t *c, unsigned long now);
void chat_civil(unsigned long t, int *y, int *mo, int *d, int *h, int *mi, int *s);

/* A typed command (text starts with '/'), answered in the control window:
 *   /name <name>                      SET_ADVERT_NAME
 *   /radio <MHz> <kHz> <SF> <CR>      SET_RADIO_PARAMS (e.g. 869.525 62.5 8 8)
 *   /power <dBm>                      SET_RADIO_TX_POWER
 *   /advert [flood]                   SEND_SELF_ADVERT
 *   /help
 * After an OK to /name, /radio or /power the settings are read again
 * (APP_START, whose SELF_INFO refreshes F1's panel). Returns 0, or -1 for a
 * command it does not know (/quit is the caller's). */
int chat_command(chat_t *c, const char *text, unsigned long now, const char *hhmm);

/* The command list, as /help prints it and the Help key shows it */
extern const char *const chat_help[];
extern const int chat_help_n;
/* Rewrites F1's panel from what is known; returns 1 if it changed. */
int chat_panel(chat_t *c);

#endif
