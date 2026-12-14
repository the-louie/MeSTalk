/* MeshCore companion protocol, the radio-to-Atari direction: the frame
 * reader and the decoders. Pure C, no TOS calls (host-tested).
 *
 * Layouts are those of upstream MeshCore a366955c,
 * examples/companion_radio/MyMesh.cpp; see docs/firmware-behaviour.md.
 * On the wire a frame from the radio is '>'
 * (0x3E), its length as 16 bits little-endian, then the frame; the first
 * byte of the frame is a response or push code. No checksum. */
#ifndef MCP_H
#define MCP_H

#define MCP_MAX_FRAME 176     /* MAX_FRAME_SIZE, BaseSerialInterface.h */
#define MCP_PUB_KEY 32
#define MCP_PREFIX 6          /* a contact is named by its key's first 6 bytes */
#define MCP_NAME 32           /* node, contact and channel names, NUL-padded */
#define MCP_PATH 64           /* MAX_PATH_SIZE */

/* Response codes (answers to commands) */
#define MCP_OK 0
#define MCP_ERR 1
#define MCP_CONTACTS_START 2
#define MCP_CONTACT 3
#define MCP_END_OF_CONTACTS 4
#define MCP_SELF_INFO 5
#define MCP_SENT 6
#define MCP_CURR_TIME 9
#define MCP_NO_MORE_MESSAGES 10
#define MCP_DEFAULT_SCOPE 28   /* GET_DEFAULT_FLOOD_SCOPE's answer */
#define MCP_BATT 12             /* GET_BATT_AND_STORAGE's answer */
#define MCP_DEVICE_INFO 13
#define MCP_CONTACT_MSG 7      /* the old layouts, queued before APP_START */
#define MCP_CHANNEL_MSG 8
#define MCP_CONTACT_MSG_V3 16
#define MCP_CHANNEL_MSG_V3 17
#define MCP_CHANNEL_INFO 18
/* Push codes (unasked) */
#define MCP_PUSH_ADVERT 0x80          /* a stored contact adverted (or was just auto-added) */
#define MCP_PUSH_PATH_UPDATED 0x81
#define MCP_PUSH_SEND_CONFIRMED 0x82
#define MCP_PUSH_MSG_WAITING 0x83
#define MCP_PUSH_LOG_RX_DATA 0x88     /* every packet the radio hears */
#define MCP_PUSH_NEW_ADVERT 0x8A      /* a node not stored (contact list full, or manual add) */
#define MCP_PUSH_CONTACTS_FULL 0x90

/* ERR's code */
#define MCP_E_UNSUPPORTED 1
#define MCP_E_NOT_FOUND 2
#define MCP_E_TABLE_FULL 3
#define MCP_E_BAD_STATE 4
#define MCP_E_FILE_IO 5
#define MCP_E_ILLEGAL_ARG 6

/* Text types */
#define MCP_TXT_PLAIN 0
#define MCP_TXT_CLI 1
#define MCP_TXT_SIGNED 2      /* 4 bytes of the sender's key precede the text */

/* --- frame reader ------------------------------------------------------- */

typedef struct {
    short state;              /* 0 wait '>', 1 length low, 2 length high, 3 body */
    unsigned short len, got;
    unsigned char buf[MCP_MAX_FRAME];
    unsigned long frames;     /* complete frames */
    unsigned long skipped;    /* bytes thrown away looking for '>' */
    unsigned long oversize;   /* lengths over MCP_MAX_FRAME (frame dropped) */
    unsigned long torn;       /* partial frames dropped by mcp_drop() */
} mcp_reader;

void mcp_reader_init(mcp_reader *r);
/* Feeds one byte. Returns the frame's length when this byte completed a
 * frame (it is in r->buf until the next call), otherwise 0. A length of 0 is
 * ignored; a length over MCP_MAX_FRAME is counted and the reader goes back
 * to looking for '>'. */
int mcp_feed(mcp_reader *r, unsigned char c);
/* Drops a partial frame (the line went quiet mid-frame: a byte was lost, and
 * the rest would swallow the next frame). Returns 1 if one was dropped. */
int mcp_drop(mcp_reader *r);

/* --- decoded frames ----------------------------------------------------- */

typedef struct {
    unsigned char adv_type, tx_power, max_tx_power;
    unsigned char pub_key[MCP_PUB_KEY];
    long lat, lon;            /* degrees x 1,000,000 */
    unsigned long freq;       /* MHz x 1000: 869525 = 869.525 MHz */
    unsigned long bw;         /* kHz x 1000: 62500 = 62.5 kHz */
    unsigned char sf, cr;
    char name[MCP_NAME + 1];
} mcp_self_info;

typedef struct {
    unsigned char fw_ver;     /* FIRMWARE_VER_CODE */
    unsigned short max_contacts;
    unsigned char max_channels;
    char build_date[13];
    char manufacturer[41];
    char version[21];
} mcp_device_info;

typedef struct {
    unsigned char pub_key[MCP_PUB_KEY];
    unsigned char type, flags;
    signed char path_len;     /* -1: no known path (flood) */
    char name[MCP_NAME + 1];
    unsigned long last_advert, lastmod;
    long lat, lon;
} mcp_contact;

typedef struct {
    unsigned char is_channel;
    unsigned char channel;    /* channel messages */
    unsigned char prefix[MCP_PREFIX];   /* direct messages: the sender */
    signed char snr4;         /* SNR x 4 */
    unsigned char path_len;   /* 0xFF: came direct, not flooded */
    unsigned char txt_type;
    unsigned long time;       /* sender's clock, seconds since 1970 */
    unsigned char text_len;
    char text[MCP_MAX_FRAME + 1];       /* UTF-8, NUL-terminated; a channel
                                           message starts "name: " */
} mcp_msg;

typedef struct {
    unsigned char index;
    char name[MCP_NAME + 1];
} mcp_channel_info;

typedef struct {
    unsigned char code;       /* the frame's first byte */
    union {
        unsigned char err;                       /* MCP_ERR */
        unsigned long count;                     /* CONTACTS_START: total */
        unsigned long lastmod;                   /* END_OF_CONTACTS */
        unsigned long time;                      /* CURR_TIME */
        struct { unsigned char flood; unsigned long ack, timeout; } sent;
        struct { unsigned long ack, trip_ms; } confirmed;
        struct { unsigned short mv; unsigned long used_kb, total_kb; } batt;
        char scope[MCP_NAME];                    /* DEFAULT_SCOPE: name, "" for none */
        unsigned char key[MCP_PUB_KEY];          /* PUSH_ADVERT, PUSH_PATH_UPDATED */
        struct { signed char snr4, rssi; unsigned char len; } rx;   /* PUSH_LOG_RX_DATA */
        mcp_self_info self;
        mcp_device_info dev;
        mcp_contact contact;                     /* CONTACT, PUSH_NEW_ADVERT */
        mcp_msg msg;
        mcp_channel_info chan;
    } u;
} mcp_event;

/* Decodes one frame. Returns 0, or -1 for a frame too short for its code or
 * a code this client does not use (ev->code still says which). */
int mcp_decode(const unsigned char *f, int len, mcp_event *ev);

/* --- commands, Atari to radio ----------------------------------------- */

/* Each writes the whole wire form, '<' (0x3C) + length (16-bit LE) + frame,
 * into out (at least MCP_MAX_WIRE bytes) and returns its length. Text
 * longer than the frame allows is cut; the 160-byte message limit is the
 * input line's business. Layouts: MyMesh.cpp handleCmdFrame(). */
#define MCP_MAX_WIRE (3 + MCP_MAX_FRAME)
#define MCP_PROTO_VER 3       /* asks for the _V3 message frames */

int mcp_app_start(unsigned char *out, const char *app_name);
int mcp_device_query(unsigned char *out);
int mcp_get_contacts(unsigned char *out, unsigned long since);   /* 0: all */
int mcp_get_channel(unsigned char *out, unsigned char index);
int mcp_sync_next(unsigned char *out);
int mcp_send_channel(unsigned char *out, unsigned char index, unsigned long time,
                     const char *text, int len);
int mcp_send_direct(unsigned char *out, unsigned char attempt, unsigned long time,
                    const unsigned char *prefix, const char *text, int len);
int mcp_get_time(unsigned char *out);
int mcp_set_time(unsigned char *out, unsigned long time);
int mcp_send_advert(unsigned char *out, int flood);   /* 0: neighbours only */
/* freq: MHz x 1000, bw: kHz x 1000, as SELF_INFO reports them */
int mcp_set_radio(unsigned char *out, unsigned long freq, unsigned long bw,
                  unsigned char sf, unsigned char cr);
int mcp_set_tx_power(unsigned char *out, signed char dbm);
int mcp_set_name(unsigned char *out, const char *name);   /* at most 31 bytes kept */
int mcp_get_contact_by_key(unsigned char *out, const unsigned char *key);
int mcp_remove_contact(unsigned char *out, const unsigned char *key);   /* OK, or ERR 2 */
int mcp_reset_path(unsigned char *out, const unsigned char *key);       /* next send floods */
int mcp_get_batt(unsigned char *out);                                   /* answer: MCP_BATT */
/* Flood scope (region): the key is sha256("#region")[0:16]. Default: kept
 * in the radio, name 0 clears it. Key: this session only, key 0 goes back
 * to the default. Both answer OK. */
int mcp_set_default_scope(unsigned char *out, const char *name, const unsigned char *key);
int mcp_get_default_scope(unsigned char *out);                          /* answer: MCP_DEFAULT_SCOPE */
int mcp_set_scope_key(unsigned char *out, const unsigned char *key);
/* SET_CHANNEL: slot index, name (at most 31 bytes kept), 16-byte secret */
int mcp_set_channel(unsigned char *out, unsigned char index, const char *name,
                    const unsigned char *secret);

#endif
