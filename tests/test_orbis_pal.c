/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Unit tests for orbis_pal (compat_win non-SEH setjmp/longjmp, pread/pwrite, truncate, rename, random). */
#include "orbis_pal/compat_win.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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
#else
    printf("PASS: test_orbis_pal (POSIX host — compat_win no-op)\n");
#endif
    return 0;
}
