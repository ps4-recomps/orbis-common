/* SPDX-License-Identifier: GPL-2.0-or-later */
/* OS-agnostic in-memory Virtual File System (VFS) overlay for runtime_file.c.
 *
 * Allows Virtual Online (Wave 3 encounters) and unit tests to supply patched
 * in-memory snapshots of /app0 game assets (gameparam.parambnd.dcx, MSB, EMEVD)
 * without ever modifying on-disk game dumps. */
#ifndef RUNTIME_VFS_H
#define RUNTIME_VFS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t *bytes;
    size_t   size;
} VfsSnapshot;

/* Hook callback invoked on guest open/stat for read-only /app0 files.
 * `guest_path`: normalized guest path (e.g. /app0/dvdroot_ps4/param/gameparam/gameparam.parambnd.dcx)
 * `host_path`:  resolved host filesystem path (read-only source bytes)
 * `is_stat`:    1 for stat/size query (must NOT roll one-shot encounter RNG), 0 for open
 * Returns 1 and fills `out` (caller takes ownership of `out->bytes` via free()) if intercepted;
 * returns 0 to fall through to normal host file I/O. */
typedef int (*VfsHookFn)(const char *guest_path, const char *host_path, int is_stat, VfsSnapshot *out);

/* Register a dynamic VFS hook (up to 8 hooks). */
int runtime_vfs_register_hook(VfsHookFn fn);

/* Explicitly bind/remove an in-memory buffer for a guest path (copied internally). */
int runtime_vfs_put(const char *guest_path, const uint8_t *bytes, size_t size);
void runtime_vfs_remove(const char *guest_path);
void runtime_vfs_clear(void);

/* Query overlay for a guest file. Returns 1 if an in-memory snapshot was produced. */
int runtime_vfs_open(const char *guest_path, const char *host_path, VfsSnapshot *out);

/* Query overlay size for stat(). Returns 1 and writes *out_size if overlaid, 0 otherwise. */
int runtime_vfs_stat_size(const char *guest_path, const char *host_path, size_t *out_size);

/* Free a VfsSnapshot returned by runtime_vfs_open(). */
void runtime_vfs_free(VfsSnapshot *snap);

#ifdef __cplusplus
}
#endif

#endif /* RUNTIME_VFS_H */
