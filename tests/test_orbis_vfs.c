/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Unit tests for orbis_vfs (runtime_vfs overlay + FromSoftware DCX/BND4/PARAM64 codecs). */
#include "orbis_vfs/from_dcx.h"
#include "orbis_vfs/runtime_vfs.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void wr_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void wr_le64(uint8_t *p, uint64_t v) {
    wr_le32(p, (uint32_t)v);
    wr_le32(p + 4, (uint32_t)(v >> 32));
}
static void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}

static void test_vfs_overlay(void) {
    runtime_vfs_clear();
    const uint8_t data[] = {1, 2, 3, 4, 5, 6, 7};
    assert(runtime_vfs_put("/app0/dvdroot_ps4/unit.bin", data, sizeof(data)) == 0);

    size_t sz = 0;
    assert(runtime_vfs_stat_size("/app0/dvdroot_ps4/unit.bin", NULL, &sz) == 1);
    assert(sz == sizeof(data));

    VfsSnapshot snap = {0};
    assert(runtime_vfs_open("/app0/dvdroot_ps4/unit.bin", NULL, &snap) == 1);
    assert(snap.size == sizeof(data) && memcmp(snap.bytes, data, sizeof(data)) == 0);
    runtime_vfs_free(&snap);

    runtime_vfs_remove("/app0/dvdroot_ps4/unit.bin");
    assert(runtime_vfs_stat_size("/app0/dvdroot_ps4/unit.bin", NULL, &sz) == 0);
}

static void test_dcx_bnd4_param64(void) {
    /* Build 64-bit PARAM (2 rows x 300 B) inside BND4 inside big-endian zlib DCX. */
    const size_t row_sz = 300;
    const size_t data_off = 0x40 + 24 * 2;
    const size_t param_sz = data_off + row_sz * 2;
    uint8_t *param = (uint8_t *)calloc(1, param_sz);
    assert(param != NULL);
    param[0x0A] = 2;
    param[0x2D] = 0x04;
    wr_le64(param + 0x40, 6040);
    wr_le64(param + 0x48, data_off);
    wr_le64(param + 0x58, 30000);
    wr_le64(param + 0x60, data_off + row_sz);
    wr_le32(param + data_off + 0xE8, 0x12345678u);

    const char *ename = "CharaInitParam.param";
    const size_t nchars = strlen(ename) + 1;
    const size_t name_off = 0x40 + 36;
    const size_t payload_off = (name_off + nchars * 2 + 15) & ~(size_t)15;
    const size_t bnd_sz = payload_off + param_sz;
    uint8_t *bnd = (uint8_t *)calloc(1, bnd_sz);
    assert(bnd != NULL);
    memcpy(bnd, "BND4", 4);
    wr_le32(bnd + 0x0C, 1);
    wr_le64(bnd + 0x20, 36);
    bnd[0x31] = 1; /* UTF-16LE */
    wr_le64(bnd + 0x40 + 8, param_sz);
    wr_le64(bnd + 0x40 + 16, param_sz);
    wr_le32(bnd + 0x40 + 24, (uint32_t)payload_off);
    wr_le32(bnd + 0x40 + 32, (uint32_t)name_off);
    for (size_t i = 0; i < nchars; ++i) bnd[name_off + i * 2] = (uint8_t)ename[i];
    memcpy(bnd + payload_off, param, param_sz);
    free(param);

    uint8_t dcx_hdr[0x4C];
    memset(dcx_hdr, 0, sizeof(dcx_hdr));
    memcpy(dcx_hdr + 0x00, "DCX\0", 4);
    memcpy(dcx_hdr + 0x18, "DCS\0", 4);
    memcpy(dcx_hdr + 0x24, "DCP\0", 4);
    memcpy(dcx_hdr + 0x28, "DFLT", 4);
    memcpy(dcx_hdr + 0x44, "DCA\0", 4);
    wr_be32(dcx_hdr + 0x48, 8);

    uint8_t *dcx = NULL;
    size_t dcx_len = 0;
    assert(orbis_dcx_recompress(bnd, bnd_sz, dcx_hdr, sizeof(dcx_hdr), 1, &dcx, &dcx_len) == 1);

    uint8_t *raw = NULL;
    size_t raw_len = 0, hdr_len = 0;
    uint8_t hdr_copy[128];
    assert(orbis_dcx_decompress(dcx, dcx_len, &raw, &raw_len, hdr_copy, &hdr_len) == 1);
    assert(hdr_len == sizeof(dcx_hdr));
    assert(raw_len == bnd_sz && memcmp(raw, bnd, bnd_sz) == 0);

    OrbisBnd4Header bh;
    assert(orbis_bnd4_parse_header(raw, raw_len, &bh) == 1);
    assert(bh.entry_count == 1 && bh.is_unicode == 1);

    OrbisBnd4Entry ent;
    assert(orbis_bnd4_get_entry(raw, raw_len, &bh, 0, &ent) == 1);
    assert(orbis_bnd4_name_contains_ci(raw, raw_len, ent.name_offset, bh.is_unicode, "charainitparam.param") == 1);

    OrbisParam64Info pi;
    assert(orbis_param64_inspect(raw + ent.data_offset, (size_t)ent.comp_size, &pi) == 1);
    assert(pi.row_count == 2 && pi.row_size == 300 && pi.is_64bit == 1);

    uint64_t rid = 0;
    uint8_t *row = NULL;
    assert(orbis_param64_get_row(raw + ent.data_offset, (size_t)ent.comp_size, &pi, 0, &rid, &row) == 1);
    assert(rid == 6040);
    assert(row[0xE8] == 0x78 && row[0xE9] == 0x56 && row[0xEA] == 0x34 && row[0xEB] == 0x12);

    free(raw);
    free(dcx);
    free(bnd);
}

int main(void) {
    test_vfs_overlay();
    test_dcx_bnd4_param64();
    printf("PASS: test_orbis_vfs (runtime_vfs + DCX/BND4/PARAM64)\n");
    return 0;
}
