/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Red-zone protection for SysV x86-64 guest stores on Windows (redzone.c).
 * Adapted from ScholarRecomp (ds2-sotfs) / Supermedo/bloodborne_pc. */
#ifndef ORBIS_PAL_REDZONE_H
#define ORBIS_PAL_REDZONE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    size_t functions;        /* functions in .eh_frame_hdr within the code segment */
    size_t leaf_functions;   /* red-zone leaf functions with stores through non-stack pointers */
    size_t skipped;          /* such functions with a jump table, left alone */
    size_t sites;            /* runs redirected */
    size_t unfit;            /* runs left alone: no room or out of jump range */
    size_t uncovered;        /* stores left unprotected: runs shorter than a jmp, or stores that read rsp */
    size_t trampoline_bytes;
} RedzoneReport;

/* Redirects the red-zone leaf functions' stores in [text_start, text_end) of `image` (offsets) to copies
 * written to `code` (`room` bytes, within a rel32 jump of the image). The image must be writable.
 * 0 on success; -1 when no .eh_frame_hdr was found. */
int redzone_protect(unsigned char *image, uint64_t text_start, uint64_t text_end, unsigned char *code, size_t room,
                    RedzoneReport *report);

#ifdef __cplusplus
}
#endif

#endif /* ORBIS_PAL_REDZONE_H */
