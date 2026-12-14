/* SHA-256 (FIPS 180-4), for hashtag channel keys: a channel named "#x"
 * has the key sha256("#x")[0:16], checked against a real radio. Flood-scope
 * region keys are made the same way. */
#ifndef SHA256_H
#define SHA256_H

void sha256(const unsigned char *data, unsigned long len, unsigned char out[32]);

#endif
