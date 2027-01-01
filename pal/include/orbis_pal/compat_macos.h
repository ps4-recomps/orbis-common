/* SPDX-License-Identifier: GPL-2.0-or-later */
/* macOS (Apple Silicon / Darwin) OS & Mach VM Platform Abstraction Layer for
 * ps4-recomps runtimes (YharnamRecomp, ScholarRecomp, CinderRecomp).
 *
 * Provides:
 *   - Zero-disk anonymous shared memory pool + < 1 TiB aliasing via mach_vm_remap
 *   - Fault-safe memory read (mach_vm_read_overwrite, replacing Linux process_vm_readv)
 *   - Darwin arm64 ucontext_t register accessors (pc, sp, lr, x0..x29)
 *   - Portable thread ID, thread name, CPU count, CSPRNG, and POSIX compat macros */
#ifndef ORBIS_PAL_COMPAT_MACOS_H
#define ORBIS_PAL_COMPAT_MACOS_H

#ifdef __APPLE__
#include <stddef.h>
#include <stdint.h>
#include <sys/mman.h>
#include <time.h>

#ifndef MAP_POPULATE
#define MAP_POPULATE 0
#endif
#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0
#endif
#ifndef CLOCK_REALTIME_COARSE
#define CLOCK_REALTIME_COARSE CLOCK_REALTIME
#endif
#ifndef CLOCK_MONOTONIC_COARSE
#define CLOCK_MONOTONIC_COARSE CLOCK_MONOTONIC
#endif
#ifndef PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP
#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP PTHREAD_RECURSIVE_MUTEX_INITIALIZER
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Allocate a contiguous anonymous virtual backing pool (`size` bytes, page-aligned) for
 * Mach VM shared aliasing. Returns 0 on success and writes base pointer to `*out_backing`. */
int orbis_mach_pool_create(size_t size, void **out_backing);

/* Release a backing pool allocated by orbis_mach_pool_create(). */
void orbis_mach_pool_destroy(void *backing, size_t size);

/* Map a shared (non-CoW) alias of [backing + pool_offset, +size) at exact address `target_addr`
 * with POSIX `prot` (PROT_NONE / PROT_READ / PROT_WRITE / PROT_EXEC).
 * Writes through either the backing view or the alias are immediately visible in both.
 * Returns 0 on success, -1 on failure (with errno set). */
int orbis_mach_pool_alias(void *backing, uint64_t pool_offset,
                          void *target_addr, size_t size, int prot);

/* Replace [target_addr, +size) with a PROT_NONE anonymous guard reservation (unaliasing).
 * Returns 0 on success, -1 on failure. */
int orbis_mach_unalias_guard(void *target_addr, size_t size);

/* Allocate `size` bytes strictly below 1 TiB (`max_end`, e.g. 0xFC00000000ULL) starting search
 * from `*cursor` (which is advanced on success). Returns mapped pointer or NULL on failure. */
void *orbis_mach_alloc_low(uintptr_t *cursor, uintptr_t min_addr, uintptr_t max_addr,
                           size_t size, int prot);

/* Fault-safe read of `size` bytes from current process address `remote_addr` into `dst`.
 * Replaces Linux process_vm_readv(getpid(), ...). Returns bytes read, or -1 on unreadable memory. */
int64_t orbis_safe_read(uintptr_t remote_addr, void *dst, size_t size);

/* Thread ID (replaces Linux syscall(SYS_gettid)). */
uint64_t orbis_tid(void);

/* Set/get current thread name (macOS pthread_setname_np takes 1 arg). */
void orbis_set_thread_name(const char *name);
void orbis_get_thread_name(char *buf, size_t cap);

/* Logical CPU count via sysctlbyname("hw.ncpu"). */
unsigned orbis_cpu_count(void);

/* Cryptographically random bytes via arc4random_buf. */
void orbis_random(void *buf, size_t size);

/* Darwin arm64 ucontext_t helpers (signal / fault handlers). */
uintptr_t orbis_uc_get_pc(const void *ucontext);
void      orbis_uc_set_pc(void *ucontext, uintptr_t pc);
uintptr_t orbis_uc_get_sp(const void *ucontext);
uintptr_t orbis_uc_get_lr(const void *ucontext);
/* Returns pointer to x0..x28 (29 uint64_t regs) in Darwin arm64 __ss, or NULL on other arches. */
uint64_t *orbis_uc_get_xregs(void *ucontext);

#ifdef __cplusplus
}
#endif
#endif /* __APPLE__ */
#endif /* ORBIS_PAL_COMPAT_MACOS_H */
