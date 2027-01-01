/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Unit tests for orbis_pal (Win64 compat_win & macOS Mach VM compat_macos). */
#include "orbis_pal/compat_win.h"
#include "orbis_pal/compat_macos.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __APPLE__
static void test_macos_pal(void) {
    /* 1. Thread ID, thread name, CPU count, CSPRNG */
    assert(orbis_tid() != 0);
    orbis_set_thread_name("orbis:pal-test");
    char tname[64] = {0};
    orbis_get_thread_name(tname, sizeof(tname));
    assert(strcmp(tname, "orbis:pal-test") == 0);
    assert(orbis_cpu_count() >= 1);

    uint8_t rnd[32] = {0};
    orbis_random(rnd, sizeof(rnd));
    int nz = 0;
    for (size_t i = 0; i < sizeof(rnd); ++i) nz |= rnd[i];
    assert(nz != 0);

    /* 2. Fault-safe memory read (valid address + unmapped address 0x1000) */
    uint64_t sentinel = 0xDEADBEEFCAFE1234ULL;
    uint64_t out = 0;
    assert(orbis_safe_read((uintptr_t)&sentinel, &out, sizeof(out)) == (int64_t)sizeof(out));
    assert(out == sentinel);
    assert(orbis_safe_read(0x1000ULL, &out, sizeof(out)) < 0);

    /* 3. Mach VM backing pool + < 1 TiB low allocation + shared aliasing */
    const size_t pool_sz = 1u << 20; /* 1 MiB (64 x 16 KiB Apple Silicon pages) */
    void *backing = NULL;
    assert(orbis_mach_pool_create(pool_sz, &backing) == 0 && backing != NULL);

    uintptr_t cursor = 0x1000000000ULL;
    void *alias_a = orbis_mach_alloc_low(&cursor, 0x1000000000ULL, 0xFC00000000ULL, 65536, PROT_NONE);
    void *alias_b = orbis_mach_alloc_low(&cursor, 0x1000000000ULL, 0xFC00000000ULL, 65536, PROT_NONE);
    assert(alias_a != NULL && (uintptr_t)alias_a < 0x10000000000ULL);
    assert(alias_b != NULL && (uintptr_t)alias_b < 0x10000000000ULL);

    assert(orbis_mach_pool_alias(backing, 65536, alias_a, 65536, PROT_READ | PROT_WRITE) == 0);
    assert(orbis_mach_pool_alias(backing, 65536, alias_b, 65536, PROT_READ) == 0);

    /* Write through alias_a -> immediately visible via both backing view and read-only alias_b */
    volatile uint32_t *pa = (volatile uint32_t *)alias_a;
    volatile uint32_t *pb = (volatile uint32_t *)alias_b;
    volatile uint32_t *pback = (volatile uint32_t *)((uint8_t *)backing + 65536);
    pa[0] = 0x59484152u;
    assert(pb[0] == 0x59484152u);
    assert(pback[0] == 0x59484152u);

    /* Write through backing view -> immediately visible through read-only alias_b (GPU write-trap pattern!) */
    pback[1] = 0x4D414335u;
    assert(pb[1] == 0x4D414335u);
    assert(pa[1] == 0x4D414335u);

    assert(orbis_mach_unalias_guard(alias_a, 65536) == 0);
    assert(orbis_mach_unalias_guard(alias_b, 65536) == 0);
    munmap(alias_a, 65536);
    munmap(alias_b, 65536);
    orbis_mach_pool_destroy(backing, pool_sz);

    printf("PASS: test_orbis_pal (macOS Apple Silicon Mach VM < 1 TiB aliasing, safe_read, tid, sysctl)\n");
}
#endif

#ifdef _WIN32
static volatile int g_jumped = 0;

static void do_longjmp(orbis_jmp_buf env) {
    orbis_longjmp(env, 42);
}

static void test_win_pal(void) {
    /* 1. Non-SEH Win64 setjmp/longjmp + bb_ and dcp_ compatibility aliases */
    orbis_jmp_buf env;
    int r = orbis_setjmp(env);
    if (r == 0) {
        g_jumped = 1;
        do_longjmp(env);
        assert(0 && "unreachable");
    }
    assert(r == 42 && g_jumped == 1);

    bb_jmp_buf bb_env;
    int rb = bb_setjmp(bb_env);
    if (rb == 0) bb_longjmp(bb_env, 0); /* value 0 must map to 1 */
    assert(rb == 1);

    /* 2. BCrypt random */
    uint8_t rnd[32] = {0};
    assert(compat_random(rnd, sizeof(rnd)) == 0);
    int nonzero = 0;
    for (size_t i = 0; i < sizeof(rnd); ++i) nonzero |= rnd[i];
    assert(nonzero != 0);

    /* 3. pread/pwrite + ftruncate + rename_replace */
    const char *p1 = "orbis_pal_test_1.tmp";
    const char *p2 = "orbis_pal_test_2.tmp";
    unlink(p1);
    unlink(p2);

    int fd = _open(p1, _O_CREAT | _O_TRUNC | _O_RDWR | _O_BINARY, 0600);
    assert(fd >= 0);
    const char msg[] = "0123456789ABCDEF";
    assert(write(fd, msg, 16) == 16);
    assert(compat_pwrite(fd, "ZZ", 2, 4) == 2);

    char buf[17] = {0};
    assert(compat_pread(fd, buf, 16, 0) == 16);
    assert(memcmp(buf, "0123ZZ6789ABCDEF", 16) == 0);

    assert(compat_ftruncate_fd(fd, 8) == 0);
    struct stat st;
    assert(fstat(fd, &st) == 0 && st.st_size == 8);
    close(fd);

    assert(compat_rename_replace(p1, p2) == 0);
    assert(access(p1, F_OK) != 0);
    assert(access(p2, F_OK) == 0);
    assert(compat_truncate_path(p2, 4) == 0);
    assert(stat(p2, &st) == 0 && st.st_size == 4);
    unlink(p2);

    /* 4. CPU times */
    int64_t u = -1, k = -1;
    assert(compat_cpu_times(0, &u, &k) == 0 && u >= 0 && k >= 0);
    printf("PASS: test_orbis_pal (Win64 non-SEH setjmp, pread/pwrite, truncate, rename, RNG)\n");
}
#endif

int main(void) {
#ifdef _WIN32
    test_win_pal();
#elif defined(__APPLE__)
    test_macos_pal();
#else
    printf("PASS: test_orbis_pal (Linux host — platform PAL no-op)\n");
#endif
    return 0;
}
