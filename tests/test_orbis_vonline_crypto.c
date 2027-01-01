/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Unit tests for orbis_vonline_crypto (RSA-2048 X9.31, AES-CWC-128, CSPRNG). */
#include "orbis_vonline/vonline_crypto.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    /* 1. Public key PEM sanity */
    const char *pem = vonline_rsa_pubkey_pem();
    assert(pem != NULL && strstr(pem, "BEGIN RSA PUBLIC KEY") != NULL);

    /* 2. CSPRNG produces non-zero bytes */
    uint8_t key[16] = {0};
    vonline_rand_bytes(key, sizeof(key));
    int nz = 0;
    for (size_t i = 0; i < sizeof(key); ++i) nz |= key[i];
    assert(nz != 0);

    /* 3. AES-CWC-128 round-trip + tamper detection */
    const uint8_t pt[] = "FRPG2 local loopback virtual online payload";
    uint8_t ct[sizeof(pt) + 64];
    uint8_t dec[sizeof(pt) + 64];
    int ct_len = vonline_cwc_encrypt(key, pt, sizeof(pt), ct);
    assert(ct_len == (int)(sizeof(pt) + 27));

    int dec_len = vonline_cwc_decrypt(key, ct, (size_t)ct_len, dec);
    assert(dec_len == (int)sizeof(pt));
    assert(memcmp(dec, pt, sizeof(pt)) == 0);

    ct[ct_len - 1] ^= 0x01;
    assert(vonline_cwc_decrypt(key, ct, (size_t)ct_len, dec) < 0);

    /* 4. RSA-2048 X9.31 private-key encryption smoke check */
    uint8_t x931_out[256];
    const uint8_t msg[] = "Hello FRPG2";
    assert(vonline_rsa_x931_encrypt(msg, sizeof(msg) - 1, x931_out) == 0);

    printf("PASS: test_orbis_vonline_crypto (PEM, CSPRNG, AES-CWC-128, RSA X9.31)\n");
    return 0;
}
