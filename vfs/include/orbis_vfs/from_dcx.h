/* SPDX-License-Identifier: GPL-2.0-or-later */
/* FromSoftware container codecs shared across Bloodborne, Dark Souls III, and DS2:
 *   - Big-endian zlib DCX (DCX\0 / DCS\0 / DCP\0 / DCA\0) unpack & fast repack
 *   - BND4 entry iteration (UTF-16LE and ASCII names)
 *   - 64-bit PARAM (format flags 0x04) row header & lookup helpers */
#ifndef ORBIS_VFS_FROM_DCX_H
#define ORBIS_VFS_FROM_DCX_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Decompress a FromSoftware zlib DCX container.
 * Copies the original header prefix (up to zlib 0x78 stream start) into `header_copy` (<= 128 B).
 * Caller frees `*out_data`. Returns 1 on success, 0 on invalid/unsupported DCX. */
int orbis_dcx_decompress(const uint8_t *in, size_t in_len,
                         uint8_t **out_data, size_t *out_len,
                         uint8_t header_copy[128], size_t *out_header_len);

/* Recompress `raw` into a valid DCX container preserving `orig_header` and updating DCS sizes.
 * `zlib_level`: 1..9 (1 = fast load-time latency, 6 = default).
 * Caller frees `*out_dcx`. Returns 1 on success, 0 on error. */
int orbis_dcx_recompress(const uint8_t *raw, size_t raw_len,
                         const uint8_t *orig_header, size_t orig_header_len,
                         int zlib_level,
                         uint8_t **out_dcx, size_t *out_dcx_len);

typedef struct {
    uint32_t entry_count;
    uint64_t entry_size;
    int      is_unicode;
} OrbisBnd4Header;

typedef struct {
    uint64_t flags;
    uint64_t comp_size;
    uint64_t uncomp_size;
    uint32_t data_offset;
    uint32_t id;
    uint32_t name_offset;
} OrbisBnd4Entry;

/* Parse a BND4 header at `bnd` (length `bnd_len`). Returns 1 if valid. */
int orbis_bnd4_parse_header(const uint8_t *bnd, size_t bnd_len, OrbisBnd4Header *out);

/* Read entry `index` from a validated BND4 buffer. Returns 1 if valid and in bounds. */
int orbis_bnd4_get_entry(const uint8_t *bnd, size_t bnd_len, const OrbisBnd4Header *hdr,
                         uint32_t index, OrbisBnd4Entry *out);

/* Case-insensitive substring check against a BND4 entry's ASCII or UTF-16LE name. */
int orbis_bnd4_name_contains_ci(const uint8_t *bnd, size_t bnd_len, uint32_t name_offset,
                                int is_unicode, const char *needle);

typedef struct {
    uint16_t row_count;
    size_t   row_size;
    int      is_64bit;
} OrbisParam64Info;

/* Inspect a 64-bit FromSoftware PARAM table (24-byte row descriptors at +0x40).
 * Infers `row_size` from adjacent row data offsets. Returns 1 if valid. */
int orbis_param64_inspect(const uint8_t *param, size_t param_len, OrbisParam64Info *out);

/* Read row descriptor `index` (ID + pointer into mutable `param` buffer). Returns 1 if in bounds. */
int orbis_param64_get_row(uint8_t *param, size_t param_len, const OrbisParam64Info *info,
                          uint16_t index, uint64_t *out_id, uint8_t **out_row);

#ifdef __cplusplus
}
#endif

#endif /* ORBIS_VFS_FROM_DCX_H */
