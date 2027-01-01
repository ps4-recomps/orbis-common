/* SPDX-License-Identifier: GPL-2.0-or-later */
/* FromSoftware DCX (zlib) + BND4 + 64-bit PARAM helpers. */
#include "orbis_vfs/from_dcx.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t rd_le64(const uint8_t *p) {
    return (uint64_t)rd_le32(p) | ((uint64_t)rd_le32(p + 4) << 32);
}

int orbis_dcx_decompress(const uint8_t *in, size_t in_len,
                         uint8_t **out_data, size_t *out_len,
                         uint8_t header_copy[128], size_t *out_header_len) {
    if (!in || !out_data || !out_len || in_len < 0x4C || memcmp(in, "DCX\0", 4) != 0) return 0;

    size_t dcs_off = 0, dca_off = 0;
    for (size_t i = 4; i + 12 <= in_len && i < 120; ++i) {
        if (!dcs_off && memcmp(in + i, "DCS\0", 4) == 0) dcs_off = i;
        if (!dca_off && memcmp(in + i, "DCA\0", 4) == 0) { dca_off = i; break; }
    }
    if (!dcs_off || !dca_off || dca_off + 8 >= in_len) return 0;

    uint32_t uncomp_sz = rd_be32(in + dcs_off + 4);
    uint32_t comp_sz   = rd_be32(in + dcs_off + 8);
    if (uncomp_sz == 0 || uncomp_sz > 128u * 1024u * 1024u) return 0;

    size_t zoff = dca_off + 8;
    while (zoff + 2 < in_len && zoff < dca_off + 32) {
        if (in[zoff] == 0x78 && (in[zoff + 1] == 0x01 || in[zoff + 1] == 0x5E ||
                                 in[zoff + 1] == 0x9C || in[zoff + 1] == 0xDA)) break;
        ++zoff;
    }
    if (zoff >= in_len || zoff > 128) return 0;
    if (comp_sz == 0 || zoff + comp_sz > in_len) comp_sz = (uint32_t)(in_len - zoff);

    uint8_t *raw = (uint8_t *)malloc(uncomp_sz);
    if (!raw) return 0;

    uLongf dest_len = (uLongf)uncomp_sz;
    int zrc = uncompress(raw, &dest_len, in + zoff, (uLong)comp_sz);
    if (zrc != Z_OK || dest_len != uncomp_sz) {
        free(raw);
        return 0;
    }

    if (header_copy && out_header_len) {
        memcpy(header_copy, in, zoff);
        *out_header_len = zoff;
    }
    *out_data = raw;
    *out_len = (size_t)dest_len;
    return 1;
}

int orbis_dcx_recompress(const uint8_t *raw, size_t raw_len,
                         const uint8_t *orig_header, size_t orig_header_len,
                         int zlib_level,
                         uint8_t **out_dcx, size_t *out_dcx_len) {
    if (!raw || !raw_len || !orig_header || !out_dcx || !out_dcx_len) return 0;
    if (orig_header_len < 0x4C || orig_header_len > 128) return 0;
    if (zlib_level < 1 || zlib_level > 9) zlib_level = 1;

    uLongf bound = compressBound((uLong)raw_len);
    uint8_t *buf = (uint8_t *)malloc(orig_header_len + (size_t)bound);
    if (!buf) return 0;

    memcpy(buf, orig_header, orig_header_len);
    uLongf comp_len = bound;
    int zrc = compress2(buf + orig_header_len, &comp_len, raw, (uLong)raw_len, zlib_level);
    if (zrc != Z_OK) {
        free(buf);
        return 0;
    }

    for (size_t i = 4; i + 12 <= orig_header_len; ++i) {
        if (memcmp(buf + i, "DCS\0", 4) == 0) {
            wr_be32(buf + i + 4, (uint32_t)raw_len);
            wr_be32(buf + i + 8, (uint32_t)comp_len);
            break;
        }
    }

    *out_dcx = buf;
    *out_dcx_len = orig_header_len + (size_t)comp_len;
    return 1;
}

int orbis_bnd4_parse_header(const uint8_t *bnd, size_t bnd_len, OrbisBnd4Header *out) {
    if (!bnd || !out || bnd_len < 64 || memcmp(bnd, "BND4", 4) != 0) return 0;
    uint32_t cnt = rd_le32(bnd + 12);
    uint64_t ent_sz = rd_le64(bnd + 32);
    if (ent_sz < 36 || 64u + (uint64_t)cnt * ent_sz > bnd_len) return 0;
    out->entry_count = cnt;
    out->entry_size = ent_sz;
    out->is_unicode = (bnd[49] != 0);
    return 1;
}

int orbis_bnd4_get_entry(const uint8_t *bnd, size_t bnd_len, const OrbisBnd4Header *hdr,
                         uint32_t index, OrbisBnd4Entry *out) {
    if (!bnd || !hdr || !out || index >= hdr->entry_count) return 0;
    size_t eoff = 64u + (size_t)index * (size_t)hdr->entry_size;
    if (eoff + 36u > bnd_len) return 0;
    out->flags       = rd_le64(bnd + eoff + 0);
    out->comp_size   = rd_le64(bnd + eoff + 8);
    out->uncomp_size = rd_le64(bnd + eoff + 16);
    out->data_offset = rd_le32(bnd + eoff + 24);
    out->id          = rd_le32(bnd + eoff + 28);
    out->name_offset = rd_le32(bnd + eoff + 32);
    return ((uint64_t)out->data_offset + out->comp_size <= bnd_len) ? 1 : 0;
}

int orbis_bnd4_name_contains_ci(const uint8_t *bnd, size_t bnd_len, uint32_t name_offset,
                                int is_unicode, const char *needle) {
    if (!bnd || !needle || name_offset >= bnd_len) return 0;
    char tmp[256];
    size_t n = 0;
    if (is_unicode) {
        for (size_t i = name_offset; i + 1 < bnd_len && n + 1 < sizeof(tmp); i += 2) {
            uint16_t ch = rd_le16(bnd + i);
            if (ch == 0) break;
            tmp[n++] = (ch < 128) ? (char)tolower((unsigned char)ch) : '?';
        }
    } else {
        for (size_t i = name_offset; i < bnd_len && n + 1 < sizeof(tmp); ++i) {
            if (bnd[i] == 0) break;
            tmp[n++] = (char)tolower((unsigned char)bnd[i]);
        }
    }
    tmp[n] = '\0';

    char low_needle[128];
    size_t nl = 0;
    while (needle[nl] && nl + 1 < sizeof(low_needle)) {
        low_needle[nl] = (char)tolower((unsigned char)needle[nl]);
        ++nl;
    }
    low_needle[nl] = '\0';
    return strstr(tmp, low_needle) != NULL;
}

int orbis_param64_inspect(const uint8_t *param, size_t param_len, OrbisParam64Info *out) {
    if (!param || !out || param_len < 0x48) return 0;
    uint16_t rcnt = rd_le16(param + 10);
    if (rcnt == 0 || 0x40u + (size_t)rcnt * 24u > param_len) return 0;
    size_t row_sz = 0;
    if (rcnt >= 2) {
        uint64_t r0 = rd_le64(param + 0x40 + 8);
        uint64_t r1 = rd_le64(param + 0x40 + 24 + 8);
        if (r1 > r0 && r1 - r0 <= 4096) row_sz = (size_t)(r1 - r0);
    } else {
        uint64_t r0 = rd_le64(param + 0x40 + 8);
        if (r0 < param_len && param_len - (size_t)r0 <= 4096) row_sz = param_len - (size_t)r0;
    }
    if (row_sz == 0) return 0;
    out->row_count = rcnt;
    out->row_size  = row_sz;
    out->is_64bit  = ((param[0x2D] & 0x04) != 0);
    return 1;
}

int orbis_param64_get_row(uint8_t *param, size_t param_len, const OrbisParam64Info *info,
                          uint16_t index, uint64_t *out_id, uint8_t **out_row) {
    if (!param || !info || index >= info->row_count) return 0;
    size_t doff = 0x40u + (size_t)index * 24u;
    if (doff + 16u > param_len) return 0;
    uint64_t rid  = rd_le64(param + doff);
    uint64_t roff = rd_le64(param + doff + 8);
    if (roff + info->row_size > param_len) return 0;
    if (out_id)  *out_id  = rid;
    if (out_row) *out_row = param + roff;
    return 1;
}
