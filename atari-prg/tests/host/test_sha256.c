/* sha256.c against Python's hashlib. */
#include <string.h>

#include "sha256.c"
#include "check.h"

static int is(const char *s, unsigned long n, const char *hex)
{
    unsigned char d[32];
    char h[65];
    int i;
    sha256((const unsigned char *)s, n, d);
    for (i = 0; i < 32; i++) {
        h[2 * i] = "0123456789abcdef"[d[i] >> 4];
        h[2 * i + 1] = "0123456789abcdef"[d[i] & 15];
    }
    h[64] = 0;
    return strncmp(h, hex, strlen(hex)) == 0;
}

int main(void)
{
    static char a[200];
    memset(a, 'a', sizeof a);
    CHECK(is("", 0, "e3b0c44298fc1c149afbf4c8996fb924"));
    CHECK(is("#test-jkg", 9, "6738858a342255208e78f50eb27e6f84"));   /* read off a real radio */
    CHECK(is("#test-se-jkp", 12, "bcc3f9de35b33e3f515f21fd7bbf0d82"));
    CHECK(is(a, 55, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318"));
    CHECK(is(a, 56, "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a"));
    CHECK(is(a, 64, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"));
    CHECK(is(a, 100, "2816597888e4a0d3a36b82b83316ab32"));
    return CHECK_DONE();
}
