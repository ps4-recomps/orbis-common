/* SPDX-License-Identifier: GPL-2.0-or-later */
/* OS-agnostic in-memory Virtual File System (VFS) overlay for runtime_file.c. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "orbis_vfs/runtime_vfs.h"

#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_VFS_HOOKS 8
#define MAX_VFS_FILES 32

typedef struct {
    int      used;
    char     guest_path[512];
    uint8_t *bytes;
    size_t   size;
} VfsEntry;

static pthread_mutex_t g_vfs_lock = PTHREAD_MUTEX_INITIALIZER;
static VfsHookFn       g_hooks[MAX_VFS_HOOKS];
static size_t          g_hook_count = 0;
static VfsEntry        g_entries[MAX_VFS_FILES];

static int path_ci_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        char ca = (*a == '\\') ? '/' : (char)tolower((unsigned char)*a);
        char cb = (*b == '\\') ? '/' : (char)tolower((unsigned char)*b);
        if (ca != cb) return 0;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

int runtime_vfs_register_hook(VfsHookFn fn) {
    if (!fn) return -1;
    pthread_mutex_lock(&g_vfs_lock);
    for (size_t i = 0; i < g_hook_count; ++i) {
        if (g_hooks[i] == fn) { pthread_mutex_unlock(&g_vfs_lock); return 0; }
    }
    if (g_hook_count >= MAX_VFS_HOOKS) {
        pthread_mutex_unlock(&g_vfs_lock);
        return -1;
    }
    g_hooks[g_hook_count++] = fn;
    pthread_mutex_unlock(&g_vfs_lock);
    return 0;
}

int runtime_vfs_put(const char *guest_path, const uint8_t *bytes, size_t size) {
    if (!guest_path || !guest_path[0]) return -1;
    uint8_t *copy = (uint8_t *)malloc(size ? size : 1);
    if (!copy) return -1;
    if (size && bytes) memcpy(copy, bytes, size);

    pthread_mutex_lock(&g_vfs_lock);
    int slot = -1;
    for (int i = 0; i < MAX_VFS_FILES; ++i) {
        if (g_entries[i].used && path_ci_eq(g_entries[i].guest_path, guest_path)) {
            free(g_entries[i].bytes);
            slot = i;
            break;
        }
        if (!g_entries[i].used && slot < 0) slot = i;
    }
    if (slot < 0) {
        pthread_mutex_unlock(&g_vfs_lock);
        free(copy);
        return -1;
    }
    g_entries[slot].used = 1;
    snprintf(g_entries[slot].guest_path, sizeof(g_entries[slot].guest_path), "%s", guest_path);
    g_entries[slot].bytes = copy;
    g_entries[slot].size = size;
    pthread_mutex_unlock(&g_vfs_lock);
    return 0;
}

void runtime_vfs_remove(const char *guest_path) {
    if (!guest_path) return;
    pthread_mutex_lock(&g_vfs_lock);
    for (int i = 0; i < MAX_VFS_FILES; ++i) {
        if (g_entries[i].used && path_ci_eq(g_entries[i].guest_path, guest_path)) {
            free(g_entries[i].bytes);
            memset(&g_entries[i], 0, sizeof(g_entries[i]));
        }
    }
    pthread_mutex_unlock(&g_vfs_lock);
}

void runtime_vfs_clear(void) {
    pthread_mutex_lock(&g_vfs_lock);
    for (int i = 0; i < MAX_VFS_FILES; ++i) {
        free(g_entries[i].bytes);
        memset(&g_entries[i], 0, sizeof(g_entries[i]));
    }
    g_hook_count = 0;
    pthread_mutex_unlock(&g_vfs_lock);
}

int runtime_vfs_open(const char *guest_path, const char *host_path, VfsSnapshot *out) {
    if (!guest_path || !out) return 0;
    out->bytes = NULL;
    out->size = 0;

    /* 1. Explicit in-memory overlay entries first. */
    pthread_mutex_lock(&g_vfs_lock);
    for (int i = 0; i < MAX_VFS_FILES; ++i) {
        if (g_entries[i].used && path_ci_eq(g_entries[i].guest_path, guest_path)) {
            size_t sz = g_entries[i].size;
            uint8_t *buf = (uint8_t *)malloc(sz ? sz : 1);
            if (!buf) { pthread_mutex_unlock(&g_vfs_lock); return 0; }
            if (sz) memcpy(buf, g_entries[i].bytes, sz);
            out->bytes = buf;
            out->size = sz;
            pthread_mutex_unlock(&g_vfs_lock);
            return 1;
        }
    }
    VfsHookFn hooks[MAX_VFS_HOOKS];
    size_t nhooks = g_hook_count;
    memcpy(hooks, g_hooks, nhooks * sizeof(VfsHookFn));
    pthread_mutex_unlock(&g_vfs_lock);

    /* 2. Dynamic hooks (invoked outside lock to avoid re-entrancy deadlocks). */
    for (size_t i = 0; i < nhooks; ++i) {
        if (hooks[i](guest_path, host_path, 0, out)) return 1;
    }
    return 0;
}

int runtime_vfs_stat_size(const char *guest_path, const char *host_path, size_t *out_size) {
    if (!guest_path || !out_size) return 0;

    pthread_mutex_lock(&g_vfs_lock);
    for (int i = 0; i < MAX_VFS_FILES; ++i) {
        if (g_entries[i].used && path_ci_eq(g_entries[i].guest_path, guest_path)) {
            *out_size = g_entries[i].size;
            pthread_mutex_unlock(&g_vfs_lock);
            return 1;
        }
    }
    VfsHookFn hooks[MAX_VFS_HOOKS];
    size_t nhooks = g_hook_count;
    memcpy(hooks, g_hooks, nhooks * sizeof(VfsHookFn));
    pthread_mutex_unlock(&g_vfs_lock);

    for (size_t i = 0; i < nhooks; ++i) {
        VfsSnapshot snap = {0};
        if (hooks[i](guest_path, host_path, 1, &snap)) {
            *out_size = snap.size;
            runtime_vfs_free(&snap);
            return 1;
        }
    }
    return 0;
}

void runtime_vfs_free(VfsSnapshot *snap) {
    if (!snap) return;
    free(snap->bytes);
    snap->bytes = NULL;
    snap->size = 0;
}
