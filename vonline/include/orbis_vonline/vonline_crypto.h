/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Self-contained cryptography for ScholarRecomp's local Virtual Online server:
 *   - Compiled-in RSA-2048 keypair (CRT Montgomery modexp + SHA-1 OAEP + X9.31)
 *   - AES-128 + CWC-128 (FRPG2 TCP Auth & UDP Game transport)
 *   - OS CSPRNG (BCryptGenRandom / /dev/urandom)
 */
#ifndef VONLINE_CRYPTO_H
#define VONLINE_CRYPTO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Returns the 426-byte LF-terminated PKCS#1 RSA public key PEM matching our compiled-in private key. */
const char *vonline_rsa_pubkey_pem(void);

/* Fill `buf` with `len` cryptographically random bytes. */
void vonline_rand_bytes(uint8_t *buf, size_t len);

/* Decrypt a 256-byte RSA-2048 OAEP (SHA-1) ciphertext. Returns plaintext length or -1 on error. */
int vonline_rsa_oaep_decrypt(const uint8_t ct[256], uint8_t *out, size_t out_cap);

/* Encrypt plaintext with RSA-2048 X9.31 private-key padding into 256-byte `out`. Returns 0 on success. */
int vonline_rsa_x931_encrypt(const uint8_t *pt, size_t pt_len, uint8_t out[256]);

/* AES-CWC-128 encrypt: writes [iv:11][tag:16][ct:pt_len] into `out` (needs pt_len + 27 bytes). Returns total length. */
int vonline_cwc_encrypt(const uint8_t key[16], const uint8_t *pt, size_t pt_len, uint8_t *out);

/* AES-CWC-128 decrypt: reads [iv:11][tag:16][ct:N], writes plaintext into `out`. Returns plaintext length or -1. */
int vonline_cwc_decrypt(const uint8_t key[16], const uint8_t *ct, size_t ct_len, uint8_t *out);

/* Client->Server UDP AES-CWC-128 decrypt:
 * reads [auth_token:8][iv:11][tag:16][pkt_type:1][ct:N] with AAD=[iv:11][auth_token:8][pkt_type:1].
 * Writes plaintext to `out` and sets `*pkt_type_out`. Returns plaintext length or -1. */
int vonline_cwc_udp_decrypt_client(const uint8_t key[16], const uint8_t *ct, size_t ct_len,
                                   uint8_t *out, uint8_t *pkt_type_out);

#ifdef __cplusplus
}
#endif

#endif /* VONLINE_CRYPTO_H */
