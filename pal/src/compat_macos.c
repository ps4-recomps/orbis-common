/* SPDX-License-Identifier: GPL-2.0-or-later */
/* macOS (Apple Silicon / Darwin) OS & Mach VM Platform Abstraction Layer implementation. */
#ifdef __APPLE__
#include "orbis_pal/compat_macos.h"

#include <errno.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/ucontext.h>
#include <unistd.h>

static vm_prot_t posix_to_vm_prot(int prot) {
    vm_prot_t r = VM_PROT_NONE;
    if (prot & PROT_READ)  r |= VM_PROT_READ;
    if (prot & PROT_WRITE) r |= VM_PROT_WRITE;
    if (prot & PROT_EXEC)  r |= VM_PROT_EXECUTE;
    return r;
}

int orbis_mach_pool_create(size_t size, void **out_backing) {
    if (!out_backing || size == 0) { errno = EINVAL; return -1; }
    mach_vm_address_t addr = 0;
    kern_return_t kr = mach_vm_allocate(mach_task_self(), &addr, (mach_vm_size_t)size, VM_FLAGS_ANYWHERE);
    if (kr != KERN_SUCCESS) {
        errno = ENOMEM;
        return -1;
    }
    *out_backing = (void *)(uintptr_t)addr;
    return 0;
}

void orbis_mach_pool_destroy(void *backing, size_t size) {
    if (!backing || size == 0) return;
    mach_vm_deallocate(mach_task_self(), (mach_vm_address_t)(uintptr_t)backing, (mach_vm_size_t)size);
}

int orbis_mach_pool_alias(void *backing, uint64_t pool_offset,
                          void *target_addr, size_t size, int prot) {
    if (!backing || !target_addr || size == 0) { errno = EINVAL; return -1; }
    mach_vm_address_t target = (mach_vm_address_t)(uintptr_t)target_addr;
    mach_vm_address_t src = (mach_vm_address_t)((uintptr_t)backing + pool_offset);
    vm_prot_t cur_prot = VM_PROT_NONE;
    vm_prot_t max_prot = VM_PROT_NONE;

    /* copy = FALSE creates a true shared physical-page alias (same backing memory as src). */
    kern_return_t kr = mach_vm_remap(
        mach_task_self(),
        &target,
        (mach_vm_size_t)size,
        0,
        VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE,
        mach_task_self(),
        src,
        FALSE,
        &cur_prot,
        &max_prot,
        VM_INHERIT_NONE
    );
    if (kr != KERN_SUCCESS) {
        errno = (kr == KERN_INVALID_ADDRESS) ? EFAULT : ENOMEM;
        return -1;
    }
    kr = mach_vm_protect(mach_task_self(), target, (mach_vm_size_t)size, FALSE, posix_to_vm_prot(prot));
    if (kr != KERN_SUCCESS) {
        errno = EACCES;
        return -1;
    }
    return 0;
}

int orbis_mach_unalias_guard(void *target_addr, size_t size) {
    if (!target_addr || size == 0) { errno = EINVAL; return -1; }
    void *r = mmap(target_addr, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    return (r == MAP_FAILED) ? -1 : 0;
}

void *orbis_mach_alloc_low(uintptr_t *cursor, uintptr_t min_addr, uintptr_t max_addr,
                           size_t size, int prot) {
    if (!cursor || size == 0 || min_addr >= max_addr) { errno = EINVAL; return NULL; }
    size_t page = (size_t)sysconf(_SC_PAGESIZE);
    if (page == 0) page = 16384;
    size = (size + page - 1) & ~(page - 1);

    uintptr_t start = (*cursor >= min_addr && *cursor < max_addr) ? *cursor : min_addr;
    start = (start + page - 1) & ~(page - 1);

    for (int pass = 0; pass < 2; ++pass) {
        uintptr_t lo = (pass == 0) ? start : min_addr;
        uintptr_t hi = (pass == 0) ? max_addr : start;
        for (uintptr_t at = lo; at + size <= hi; ) {
            mach_vm_address_t addr = (mach_vm_address_t)at;
            kern_return_t kr = mach_vm_allocate(mach_task_self(), &addr, (mach_vm_size_t)size, VM_FLAGS_FIXED);
            if (kr == KERN_SUCCESS) {
                if (prot != (PROT_READ | PROT_WRITE)) {
                    mach_vm_protect(mach_task_self(), addr, (mach_vm_size_t)size, FALSE, posix_to_vm_prot(prot));
                }
                *cursor = (uintptr_t)addr + size;
                return (void *)(uintptr_t)addr;
            }
            /* Step past collision in 2 MiB (or size) increments to keep scan fast. */
            uintptr_t step = (size > (2u << 20)) ? (2u << 20) : ((size > page) ? size : (64u << 10));
            at = (at + step + page - 1) & ~(page - 1);
        }
    }
    errno = ENOMEM;
    return NULL;
}

int64_t orbis_safe_read(uintptr_t remote_addr, void *dst, size_t size) {
    if (!remote_addr || !dst || size == 0) return -1;
    mach_vm_size_t out_size = 0;
    kern_return_t kr = mach_vm_read_overwrite(
        mach_task_self(),
        (mach_vm_address_t)remote_addr,
        (mach_vm_size_t)size,
        (mach_vm_address_t)(uintptr_t)dst,
        &out_size
    );
    return (kr == KERN_SUCCESS) ? (int64_t)out_size : -1;
}

uint64_t orbis_tid(void) {
    uint64_t tid = 0;
    pthread_threadid_np(NULL, &tid);
    return tid;
}

void orbis_set_thread_name(const char *name) {
    if (name && *name) pthread_setname_np(name);
}

void orbis_get_thread_name(char *buf, size_t cap) {
    if (!buf || cap == 0) return;
    if (pthread_getname_np(pthread_self(), buf, cap) != 0 || !buf[0]) {
        buf[0] = '?';
        if (cap > 1) buf[1] = '\0';
    }
}

unsigned orbis_cpu_count(void) {
    int n = 0;
    size_t sz = sizeof(n);
    if (sysctlbyname("hw.ncpu", &n, &sz, NULL, 0) == 0 && n > 0) return (unsigned)n;
    long sc = sysconf(_SC_NPROCESSORS_ONLN);
    return sc > 0 ? (unsigned)sc : 1u;
}

void orbis_random(void *buf, size_t size) {
    if (buf && size > 0) arc4random_buf(buf, size);
}

uintptr_t orbis_uc_get_pc(const void *ucontext) {
#if defined(__aarch64__) || defined(__arm64__)
    const ucontext_t *uc = (const ucontext_t *)ucontext;
    return (uc && uc->uc_mcontext) ? (uintptr_t)uc->uc_mcontext->__ss.__pc : 0;
#else
    (void)ucontext;
    return 0;
#endif
}

void orbis_uc_set_pc(void *ucontext, uintptr_t pc) {
#if defined(__aarch64__) || defined(__arm64__)
    ucontext_t *uc = (ucontext_t *)ucontext;
    if (uc && uc->uc_mcontext) uc->uc_mcontext->__ss.__pc = (uint64_t)pc;
#else
    (void)ucontext; (void)pc;
#endif
}

uintptr_t orbis_uc_get_sp(const void *ucontext) {
#if defined(__aarch64__) || defined(__arm64__)
    const ucontext_t *uc = (const ucontext_t *)ucontext;
    return (uc && uc->uc_mcontext) ? (uintptr_t)uc->uc_mcontext->__ss.__sp : 0;
#else
    (void)ucontext;
    return 0;
#endif
}

uintptr_t orbis_uc_get_lr(const void *ucontext) {
#if defined(__aarch64__) || defined(__arm64__)
    const ucontext_t *uc = (const ucontext_t *)ucontext;
    return (uc && uc->uc_mcontext) ? (uintptr_t)uc->uc_mcontext->__ss.__lr : 0;
#else
    (void)ucontext;
    return 0;
#endif
}

uint64_t *orbis_uc_get_xregs(void *ucontext) {
#if defined(__aarch64__) || defined(__arm64__)
    ucontext_t *uc = (ucontext_t *)ucontext;
    return (uc && uc->uc_mcontext) ? (uint64_t *)uc->uc_mcontext->__ss.__x : NULL;
#else
    (void)ucontext;
    return NULL;
#endif
}
#endif /* __APPLE__ */
