/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Red-zone protection for guest stores on Windows.
 *
 * Windows writes an exception's frame right below rsp (with the compact XSAVE layout, as on
 * Intel 12th generation and later, up to 0x28 bytes into it). A System V leaf function keeps
 * live locals in the 128 bytes below rsp (the red zone), which the PS4 and Linux leave alone.
 * When such a function stores to a page the GPU tracker write-protected, the store faults, is
 * resolved and resumed, and the function's locals have been overwritten.
 *
 * At start-up the eboot's leaf functions that use the red zone are found (function bounds from
 * .eh_frame_hdr, instructions decoded with Zydis) and each run of their instructions holding
 * stores through non-stack pointers is redirected to a copy in which every such store runs
 * with rsp 128 bytes lower (lea leaves the flags alone). Nothing in a redirected run may be a
 * branch target, rip-relative, segment-prefixed or change rsp, so the copy behaves the same.
 * Everything is computed from the player's own image in memory; nothing game-derived is stored.
 *
 * The approach is Supermedo/bloodborne_pc's (tools/redzone_sites.py and
 * scripts/link_modules.protect_red_zones, GPL-2.0-or-later), done here at load time in C. */
#include "orbis_pal/redzone.h"
#include <Zydis/Zydis.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint64_t address;
    uint8_t length;
    uint8_t movable, store, flow, call;
    uint8_t stack_value; /* reads or writes rsp as a register: a wrapped store would see it moved */
    uint64_t target;     /* direct jump target, 0 if none */
    uint8_t jump_table;  /* indirect jump that is not rip-relative: targets unknown */
} Insn;

static const unsigned char LEA_DOWN[] = {0x48, 0x8d, 0x64, 0x24, 0x80};                   /* lea rsp,[rsp-0x80] */
static const unsigned char LEA_UP[] = {0x48, 0x8d, 0xa4, 0x24, 0x80, 0x00, 0x00, 0x00};   /* lea rsp,[rsp+0x80] */

static int is_stack_register(ZydisRegister r) {
    return r == ZYDIS_REGISTER_RSP || r == ZYDIS_REGISTER_ESP || r == ZYDIS_REGISTER_SP || r == ZYDIS_REGISTER_SPL;
}

/* .eh_frame_hdr (version 1, eh_frame_ptr pcrel|sdata4, count udata4, table datarel|sdata4) inside
 * the code segment: its sorted table of function starts, validated before use. */
static size_t function_starts(const unsigned char *image, uint64_t text_start, uint64_t text_end, uint64_t **out) {
    for (uint64_t at = text_start; at + 16 <= text_end; ++at) {
        if (image[at] != 1 || image[at + 1] != 0x1b || image[at + 2] != 0x03 || image[at + 3] != 0x3b) continue;
        uint32_t count;
        memcpy(&count, image + at + 8, 4);
        if (!count || count > 1000000 || at + 12 + (uint64_t)count * 8 > text_end) continue;
        uint64_t *starts = malloc(sizeof(*starts) * (count + 1));
        if (!starts) return 0;
        size_t n = 0;
        int sorted = 1;
        for (uint32_t i = 0; i < count; ++i) {
            int32_t rel;
            memcpy(&rel, image + at + 12 + (uint64_t)i * 8, 4);
            const uint64_t start = at + (int64_t)rel;
            if (start < text_start || start >= text_end) continue;
            if (n && start <= starts[n - 1]) { sorted = 0; break; }
            starts[n++] = start;
        }
        if (!sorted || !n || n < count / 2) { free(starts); continue; }
        starts[n] = at > starts[n - 1] ? at : text_end; /* the code ends where the unwind tables start */
        *out = starts;
        return n;
    }
    return 0;
}

/* Decodes [start, end): 0 when the function cannot be analysed (undecodable, not a leaf). */
static size_t decode(const ZydisDecoder *decoder, const unsigned char *image, uint64_t start, uint64_t end,
                     Insn **out, size_t *capacity) {
    size_t n = 0;
    for (uint64_t at = start; at < end;) {
        ZydisDecodedInstruction insn;
        ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
        if (!ZYAN_SUCCESS(ZydisDecoderDecodeFull(decoder, image + at, end - at, &insn, ops))) return 0;
        if (n == *capacity) {
            size_t grown = *capacity ? *capacity * 2 : 256;
            Insn *bigger = realloc(*out, grown * sizeof(Insn));
            if (!bigger) return 0;
            *out = bigger; *capacity = grown;
        }
        Insn *i = &(*out)[n++];
        memset(i, 0, sizeof(*i));
        i->address = at;
        i->length = insn.length;
        const ZydisInstructionCategory cat = insn.meta.category;
        i->call = cat == ZYDIS_CATEGORY_CALL;
        if (i->call) return 0; /* not a leaf: no red zone */
        i->flow = cat == ZYDIS_CATEGORY_COND_BR || cat == ZYDIS_CATEGORY_UNCOND_BR || cat == ZYDIS_CATEGORY_RET ||
                  cat == ZYDIS_CATEGORY_INTERRUPT || cat == ZYDIS_CATEGORY_SYSTEM;
        int writes_stack = 0, rip_relative = 0;
        for (uint8_t k = 0; k < insn.operand_count; ++k) {
            const ZydisDecodedOperand *op = &ops[k];
            if (op->type == ZYDIS_OPERAND_TYPE_REGISTER && is_stack_register(op->reg.value)) {
                i->stack_value = 1;
                if (op->actions & ZYDIS_OPERAND_ACTION_MASK_WRITE) writes_stack = 1;
            }
            if (op->type == ZYDIS_OPERAND_TYPE_MEMORY && op->mem.base == ZYDIS_REGISTER_RIP) rip_relative = 1;
        }
        if (cat == ZYDIS_CATEGORY_COND_BR || cat == ZYDIS_CATEGORY_UNCOND_BR) {
            const ZydisDecodedOperand *op = &ops[0];
            ZyanU64 target;
            if (op->type == ZYDIS_OPERAND_TYPE_IMMEDIATE && ZYAN_SUCCESS(ZydisCalcAbsoluteAddress(&insn, op, at, &target)))
                i->target = target;
            else if (!(op->type == ZYDIS_OPERAND_TYPE_MEMORY && op->mem.base == ZYDIS_REGISTER_RIP))
                i->jump_table = 1;
        }
        i->movable = !i->flow && !writes_stack && !rip_relative &&
                     !(insn.attributes & (ZYDIS_ATTRIB_HAS_SEGMENT_FS | ZYDIS_ATTRIB_HAS_SEGMENT_GS));
        at += insn.length;
    }
    return n;
}

/* Prologue: rsp after it and rbp as a frame pointer, both relative to the entry rsp. */
static void stack_layout(const ZydisDecoder *decoder, const unsigned char *image, const Insn *insns, size_t n,
                         int64_t *body_rsp, int *has_rbp, int64_t *rbp) {
    *body_rsp = 0; *has_rbp = 0; *rbp = 0;
    for (size_t k = 0; k < n; ++k) {
        ZydisDecodedInstruction insn;
        ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
        if (!ZYAN_SUCCESS(ZydisDecoderDecodeFull(decoder, image + insns[k].address, insns[k].length, &insn, ops))) return;
        if (insn.mnemonic == ZYDIS_MNEMONIC_PUSH) { *body_rsp -= 8; continue; }
        if (insn.mnemonic == ZYDIS_MNEMONIC_SUB && ops[0].type == ZYDIS_OPERAND_TYPE_REGISTER &&
            ops[0].reg.value == ZYDIS_REGISTER_RSP && ops[1].type == ZYDIS_OPERAND_TYPE_IMMEDIATE) {
            *body_rsp -= (int64_t)ops[1].imm.value.s; continue;
        }
        if (insn.mnemonic == ZYDIS_MNEMONIC_MOV && ops[0].type == ZYDIS_OPERAND_TYPE_REGISTER &&
            ops[0].reg.value == ZYDIS_REGISTER_RBP && ops[1].type == ZYDIS_OPERAND_TYPE_REGISTER &&
            ops[1].reg.value == ZYDIS_REGISTER_RSP) {
            *has_rbp = 1; *rbp = *body_rsp; continue;
        }
        return;
    }
}

/* Red-zone use and the stores through non-stack pointers, marked on the instructions. */
static int classify(const ZydisDecoder *decoder, const unsigned char *image, Insn *insns, size_t n) {
    int64_t body_rsp, rbp;
    int has_rbp;
    stack_layout(decoder, image, insns, n, &body_rsp, &has_rbp, &rbp);
    int red_zone = 0, stores = 0;
    for (size_t k = 0; k < n; ++k) {
        ZydisDecodedInstruction insn;
        ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
        if (!ZYAN_SUCCESS(ZydisDecoderDecodeFull(decoder, image + insns[k].address, insns[k].length, &insn, ops))) return 0;
        const int no_access = insn.mnemonic == ZYDIS_MNEMONIC_LEA || insn.mnemonic == ZYDIS_MNEMONIC_NOP ||
                              insn.meta.category == ZYDIS_CATEGORY_PREFETCH;
        for (uint8_t j = 0; j < insn.operand_count_visible; ++j) {
            const ZydisDecodedOperand *op = &ops[j];
            if (op->type != ZYDIS_OPERAND_TYPE_MEMORY) continue;
            const ZydisRegister base = op->mem.base;
            const int64_t disp = op->mem.disp.has_displacement ? op->mem.disp.value : 0;
            if (base == ZYDIS_REGISTER_RSP && disp < 0) red_zone = 1;
            if (has_rbp && base == ZYDIS_REGISTER_RBP && rbp + disp < body_rsp) red_zone = 1;
            if ((op->actions & ZYDIS_OPERAND_ACTION_MASK_WRITE) && !no_access && base != ZYDIS_REGISTER_RSP &&
                base != ZYDIS_REGISTER_RIP && !(has_rbp && base == ZYDIS_REGISTER_RBP)) {
                insns[k].store = 1;
                if (insns[k].stack_value) insns[k].movable = 0; /* e.g. mov [rdi],rsp: left alone */
                stores = 1;
            }
        }
    }
    return red_zone && stores;
}

static int is_target(const Insn *insns, size_t n, uint64_t address) {
    for (size_t k = 0; k < n; ++k) if (insns[k].target == address) return 1;
    return 0;
}

/* Redirects one site [insns[first], insns[last]] to a copy at `code`. Returns the bytes used, 0 if it
 * does not fit. */
static size_t redirect(unsigned char *image, const Insn *insns, size_t first, size_t last, unsigned char *code,
                       size_t room) {
    size_t used = 0;
    const uint64_t begin = insns[first].address, end = insns[last].address + insns[last].length;
    for (size_t k = first; k <= last; ++k) {
        const size_t need = insns[k].length + (insns[k].store ? sizeof(LEA_DOWN) + sizeof(LEA_UP) : 0);
        if (used + need + 5 + 16 > room) return 0;
        if (insns[k].store) { memcpy(code + used, LEA_DOWN, sizeof(LEA_DOWN)); used += sizeof(LEA_DOWN); }
        memcpy(code + used, image + insns[k].address, insns[k].length);
        used += insns[k].length;
        if (insns[k].store) { memcpy(code + used, LEA_UP, sizeof(LEA_UP)); used += sizeof(LEA_UP); }
    }
    const int64_t back = (int64_t)((image + end) - (code + used + 5));
    const int64_t there = (int64_t)(code - (image + begin + 5));
    if (back != (int32_t)back || there != (int32_t)there) return 0;
    code[used] = 0xe9;
    int32_t rel = (int32_t)back;
    memcpy(code + used + 1, &rel, 4);
    used += 5;
    while (used % 16) code[used++] = 0xcc;
    image[begin] = 0xe9;
    rel = (int32_t)there;
    memcpy(image + begin + 1, &rel, 4);
    memset(image + begin + 5, 0xcc, end - begin - 5);
    return used;
}

int redzone_protect(unsigned char *image, uint64_t text_start, uint64_t text_end, unsigned char *code, size_t room,
                    RedzoneReport *report) {
    memset(report, 0, sizeof(*report));
    uint64_t *starts = NULL;
    const size_t count = function_starts(image, text_start, text_end, &starts);
    if (!count) return -1;
    ZydisDecoder decoder;
    ZydisDecoderInit(&decoder, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);
    Insn *insns = NULL;
    size_t capacity = 0, used = 0;
    report->functions = count;
    for (size_t f = 0; f < count; ++f) {
        const uint64_t start = starts[f], end = starts[f + 1];
        /* Cheap filter: [rsp-disp8] (ModRM mod=01 rm=100, SIB 0x24, negative disp8) or mov rbp,rsp. */
        int candidate = 0;
        for (uint64_t a = start; a + 2 < end && !candidate; ++a) {
            const unsigned char m = image[a];
            if ((m & 0xc7) == 0x44 && image[a + 1] == 0x24 && image[a + 2] >= 0x80) candidate = 1;
            if (m == 0x48 && image[a + 1] == 0x89 && image[a + 2] == 0xe5) candidate = 1;
        }
        if (!candidate) continue;
        const size_t n = decode(&decoder, image, start, end, &insns, &capacity);
        if (!n || !classify(&decoder, image, insns, n)) continue;
        int jump_table = 0;
        for (size_t k = 0; k < n; ++k) if (insns[k].jump_table) jump_table = 1;
        if (jump_table) { ++report->skipped; continue; }
        ++report->leaf_functions;
        /* Runs of movable instructions; a branch target starts a new run. */
        for (size_t k = 0; k < n;) {
            if (!insns[k].movable) { report->uncovered += insns[k].store; ++k; continue; }
            size_t run_end = k + 1;
            while (run_end < n && insns[run_end].movable && !is_target(insns, n, insns[run_end].address)) ++run_end;
            size_t first = SIZE_MAX, last = 0;
            for (size_t j = k; j < run_end; ++j) if (insns[j].store) { if (first == SIZE_MAX) first = j; last = j; }
            if (first != SIZE_MAX) {
                uint64_t bytes = insns[last].address + insns[last].length - insns[first].address;
                while (bytes < 5 && (last + 1 < run_end || first > k)) {
                    if (last + 1 < run_end) ++last; else --first;
                    bytes = insns[last].address + insns[last].length - insns[first].address;
                }
                if (bytes >= 5) {
                    const size_t taken = redirect(image, insns, first, last, code + used, room - used);
                    if (taken) { used += taken; ++report->sites; }
                    else ++report->unfit;
                } else {
                    for (size_t j = first; j <= last; ++j) report->uncovered += insns[j].store;
                }
            }
            k = run_end;
        }
    }
    free(insns);
    free(starts);
    report->trampoline_bytes = used;
    return 0;
}
