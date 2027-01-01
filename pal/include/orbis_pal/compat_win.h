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
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <direct.h>
#include <process.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#ifndef _SSIZE_T_DEFINED
#include <BaseTsd.h>
typedef SSIZE_T ssize_t;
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

/* Windows opens files in text mode by default, translating LF <-> CRLF. */
#define open(path, flags, ...) _open((path), (flags) | _O_BINARY, ##__VA_ARGS__)
#define close _close
#define read _read
#define write _write
#define lseek _lseeki64
#define fstat _fstat64
#define stat _stat64
#define fsync _commit
#define mkdir(path, mode) ((void)(mode), _mkdir(path))
#define unlink _unlink
#define rmdir _rmdir
#define getpid _getpid
#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & _S_IFMT) == _S_IFDIR)
#endif
#ifndef S_ISREG
#define S_ISREG(m) (((m) & _S_IFMT) == _S_IFREG)
#endif
#ifndef F_OK
#define F_OK 0
#define W_OK 2
#define R_OK 4
#endif
#define access _access

#ifdef __cplusplus
extern "C" {
#endif

/* Positioned I/O that does not disturb the file pointer. */
ssize_t compat_pread(int fd, void *buffer, size_t size, int64_t offset);
ssize_t compat_pwrite(int fd, const void *buffer, size_t size, int64_t offset);
#define pread compat_pread
#define pwrite compat_pwrite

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
#define bb_setjmp  orbis_setjmp
#define bb_longjmp orbis_longjmp
#define dcp_setjmp  orbis_setjmp
#define dcp_longjmp orbis_longjmp

#ifdef __cplusplus
}
#endif
#endif /* _WIN32 */
#endif /* ORBIS_PAL_COMPAT_WIN_H */
