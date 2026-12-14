/* Little-endian fields of the MeshCore companion protocol. The 68000 is
 * big-endian and faults on word or long access at an odd address, so every
 * field is assembled byte by byte. */
#ifndef LE_H
#define LE_H

static inline unsigned short le16(const unsigned char *p)
{
    return (unsigned short)(p[0] | (p[1] << 8));
}

static inline unsigned long le32(const unsigned char *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

/* Signed 32 bits (lat/lon), right on the host too, where long is 64 bits. */
static inline long sle32(const unsigned char *p)
{
    unsigned long v = le32(p);
    return (v & 0x80000000UL) ? -(long)(~v & 0xffffffffUL) - 1 : (long)v;
}

static inline void put_le16(unsigned char *p, unsigned short v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

static inline void put_le32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

#endif
