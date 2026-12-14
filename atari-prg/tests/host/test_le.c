/* le.h against byte layouts as the radio sends them. */
#include "le.h"
#include "check.h"

int main(void)
{
    /* SELF_INFO carries the frequency x1000: 869.525 MHz -> 869525 */
    static const unsigned char freq[4] = {0x95, 0x44, 0x0d, 0x00};
    static const unsigned char len[2] = {0xb0, 0x00};   /* 176, the largest frame */
    unsigned char b[5] = {0xee, 0xee, 0xee, 0xee, 0xee};

    CHECK(le32(freq) == 869525UL);
    CHECK(le16(len) == 176);
    CHECK(le32((const unsigned char *)"\xff\xff\xff\xff") == 0xffffffffUL);

    CHECK(sle32((const unsigned char *)"\xb2\x9e\x43\xff") == -12345678L);
    CHECK(sle32((const unsigned char *)"\x00\x00\x00\x80") == -2147483647L - 1);
    CHECK(sle32((const unsigned char *)"\xf2\xa8\x71\x03") == 57780466L);
    put_le32(b, 0x6745a3c1UL);
    CHECK(b[0] == 0xc1 && b[1] == 0xa3 && b[2] == 0x45 && b[3] == 0x67 && b[4] == 0xee);
    put_le16(b + 1, 0x1234);
    CHECK(b[1] == 0x34 && b[2] == 0x12 && b[3] == 0x67);
    return CHECK_DONE();
}
