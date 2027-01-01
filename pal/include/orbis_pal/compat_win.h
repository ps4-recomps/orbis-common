/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Windows (MSYS2 MinGW-w64 / CLANG64 + winpthreads) counterparts of the POSIX calls used by
 * PS4 recompilation runtimes (ScholarRecomp, YharnamRecomp, CinderRecomp).
 *
 * Included through runtime.h after the C library headers. Paths are UTF-8 (the executable
 * manifest selects the UTF-8 activeCodePage). */
#ifndef ORBIS_PAL_COMPAT_WIN_H
#define ORBIS_PAL_COMPAT_WIN_H

#ifdef _WIN32
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <time.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <direct.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>

#ifndef O_NONBLOCK
#define O_NONBLOCK 0
#endif
#ifndef O_SYNC
#define O_SYNC 0
#endif
#ifndef O_CLOEXEC
#define O_CLOEXEC _O_NOINHERIT
#endif
#ifndef O_DIRECTORY
#define O_DIRECTORY 0
#endif
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#ifndef CLOCK_REALTIME_COARSE
#define CLOCK_REALTIME_COARSE CLOCK_REALTIME
#endif
/* struct tm without tm_gmtoff: see compat_utc_offset. */
#define localtime_r(time_p, out) (localtime_s((out), (time_p)) ? NULL : (out))
#ifndef PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP
#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP PTHREAD_RECURSIVE_MUTEX_INITIALIZER
#endif
/* Protection bits for runtime_low_map and the memory backend (mapped to PAGE_* there). */
#ifndef PROT_NONE
#define PROT_NONE 0
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* POSIX mkdir has a mode; the CRT's does not. */
static inline int compat_mkdir(const char *path, int mode) { (void)mode; return _mkdir(path); }
#define mkdir(path, mode) compat_mkdir(path, mode)

/* Positioned I/O that leaves the file offset unchanged. */
ssize_t compat_pread(int fd, void *buffer, size_t size, int64_t offset);
ssize_t compat_pwrite(int fd, const void *buffer, size_t size, int64_t offset);
#define pread compat_pread
#define pwrite compat_pwrite

static inline int compat_fsync(int fd) { return _commit(fd); }
#define fsync compat_fsync

static inline char *compat_realpath(const char *path, char *out) { return _fullpath(out, path, PATH_MAX); }
#define realpath compat_realpath

/* Local offset from UTC at epoch second `t`, in seconds (POSIX tm_gmtoff). */
long compat_utc_offset(time_t t);
/* Cryptographically random bytes (BCryptGenRandom). Returns 0 on success. */
int compat_random(void *buffer, size_t size);
/* Sub-millisecond sleep via high-resolution waitable timer. */
void compat_sleep_ns(uint64_t ns);
/* Recursively remove a file or directory tree. Returns 0 on success. */
int compat_remove_tree(const char *path);
/* Map a Win32 GetLastError() code to a POSIX errno value. */
int compat_errno_from_win32(unsigned long error);
/* User and kernel CPU time of the process (who=0) or calling thread (who=1), microseconds. */
int compat_cpu_times(int who, int64_t *user_us, int64_t *kernel_us);
/* Windows MoveFileExA(MOVEFILE_REPLACE_EXISTING) atomic replace. */
int compat_rename_replace(const char *from, const char *to);
/* Truncate a file by path or descriptor using Win32 / CRT 64-bit size APIs. */
int compat_truncate_path(const char *path, int64_t length);
int compat_ftruncate_fd(int fd, int64_t length);

/* setjmp/longjmp without SEH unwinding (guest frames have no unwind data) that saves every
 * Win64 callee-saved register, xmm6-15 included. clang's __builtin_longjmp restores a wrong
 * frame pointer on Win64. orbis_longjmp may also be entered from a Win32 VEH handler. */
typedef unsigned long long orbis_jmp_buf[32];
__attribute__((returns_twice)) int orbis_setjmp(orbis_jmp_buf buffer);
__attribute__((noreturn)) void orbis_longjmp(orbis_jmp_buf buffer, int value);

/* Compatibility aliases for YharnamRecomp (bb_*) and ScholarRecomp (dcp_*). */
typedef orbis_jmp_buf bb_jmp_buf;
typedef orbis_jmp_buf dcp_jmp_buf;
#define bb_setjmp   orbis_setjmp
#define bb_longjmp  orbis_longjmp
#define dcp_setjmp  orbis_setjmp
#define dcp_longjmp orbis_longjmp

#ifdef __cplusplus
}
#endif
#endif /* _WIN32 */
#endif /* ORBIS_PAL_COMPAT_WIN_H */
