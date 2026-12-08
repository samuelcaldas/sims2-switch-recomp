/* rename_replace: rename a file over an existing one, also on Horizon.
 *
 * Purpose: POSIX rename() replaces an existing target in one step, and the port saves files that way (write a .tmp,
 * then rename it over the old file). libnx's rename passes the call to the FS service and never removes the target
 * (VERIFIED-SRC: nx/source/runtime/devices/fs_dev.c fsdev_rename, read 2026-12-08); the service refuses an existing
 * target, which libnx reports as EEXIST (result 0x402). On the console (hw-run-20261208-184150) and in every emulator
 * SD card, registry.txt kept its first save and each later save stayed in registry.txt.tmp; sims2-log.prev.txt kept
 * the first rotated log.
 *
 * How: when the first rename fails with EEXIST, the old target is renamed aside (to + RENAME_REPLACE_ASIDE), the
 * source takes its name, and the copy set aside is deleted. When the source cannot take the name, the old target is
 * renamed back, so a failure leaves both files as they were: callers that delete their .tmp after a failed rename
 * lose nothing. Only a file replaces a file. Names that differ only in case are refused (FAT matches names without
 * case, so that target is the source itself). A replace cut short by a crash leaves the target missing and the new
 * file under the source name, or the old one under the aside name; rename_replace_recover puts one of them back.
 * Every failure returns RENAME_REPLACE_FAILED with errno set.
 *
 * Header-only and pure: the caller supplies the file operations (switch/tests/rename_replace_check.c uses a fake
 * file system); rename_replace() and rename_replace_recover() use the C library's.
 */
#ifndef SWITCH_HOST_RENAME_REPLACE_H
#define SWITCH_HOST_RENAME_REPLACE_H

#include <errno.h>
#include <stdio.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define RENAME_REPLACE_MOVED 0     /* the first rename worked: no target, or a rename that replaces (POSIX) */
#define RENAME_REPLACE_REPLACED 1  /* the target existed (EEXIST) and now holds the source */
#define RENAME_REPLACE_FAILED (-1) /* errno says why; source and target are as they were */

#define RENAME_REPLACE_ASIDE ".replace-old"   /* suffix of the old target while it is replaced */
#define RENAME_REPLACE_PATH_BYTES 2112        /* the host paths of android/host/files.c are at most 2048 bytes */

/* What a path names, as the `kind` operation answers. */
#define RENAME_REPLACE_NONE 0      /* nothing (ENOENT) */
#define RENAME_REPLACE_FILE 1      /* a regular file */
#define RENAME_REPLACE_OTHER 2     /* a folder, or something that could not be told apart */

struct rename_replace_ops {
    int (*rename_file)(void *user, const char *from, const char *to);  /* 0 or -1 with errno, like rename() */
    int (*unlink_file)(void *user, const char *path);                  /* 0 or -1 with errno, like unlink() */
    int (*kind)(void *user, const char *path);                         /* RENAME_REPLACE_NONE, _FILE or _OTHER */
    void *user;
};

static inline int rename_replace_valid(const struct rename_replace_ops *ops)
{
    return ops && ops->rename_file && ops->unlink_file && ops->kind;
}

static inline int rename_replace_aside_name(char *aside, size_t bytes, const char *path)
{
    int length = snprintf(aside, bytes, "%s%s", path, RENAME_REPLACE_ASIDE);
    return length >= 0 && (size_t)length < bytes;
}

/* After the first rename failed with EEXIST: checks both sides, then swaps the target out. */
static inline int rename_replace_swap(const struct rename_replace_ops *ops, const char *from, const char *to)
{
    int target = ops->kind(ops->user, to);
    if (target == RENAME_REPLACE_NONE)    /* gone since the first try */
        return ops->rename_file(ops->user, from, to) == 0 ? RENAME_REPLACE_MOVED : RENAME_REPLACE_FAILED;
    if (target != RENAME_REPLACE_FILE) { errno = EISDIR; return RENAME_REPLACE_FAILED; }
    int source = ops->kind(ops->user, from);
    if (source != RENAME_REPLACE_FILE) { errno = source == RENAME_REPLACE_NONE ? ENOENT : ENOTDIR; return RENAME_REPLACE_FAILED; }
    char aside[RENAME_REPLACE_PATH_BYTES];
    if (!rename_replace_aside_name(aside, sizeof aside, to)) { errno = ENAMETOOLONG; return RENAME_REPLACE_FAILED; }
    if (ops->unlink_file(ops->user, aside) != 0 && errno != ENOENT) return RENAME_REPLACE_FAILED;  /* an older one */
    if (ops->rename_file(ops->user, to, aside) != 0) return RENAME_REPLACE_FAILED;
    if (ops->rename_file(ops->user, from, to) != 0) {
        int error = errno;
        (void)ops->rename_file(ops->user, aside, to);
        errno = error;
        return RENAME_REPLACE_FAILED;
    }
    (void)ops->unlink_file(ops->user, aside);   /* a copy left behind is removed by the next replace */
    return RENAME_REPLACE_REPLACED;
}

/* Renames `from` to `to`, replacing a file at `to`; returns one of the RENAME_REPLACE_* results. */
static inline int rename_replace_with(const struct rename_replace_ops *ops, const char *from, const char *to)
{
    if (!rename_replace_valid(ops) || !from || !to) { errno = EINVAL; return RENAME_REPLACE_FAILED; }
    if (ops->rename_file(ops->user, from, to) == 0) return RENAME_REPLACE_MOVED;
    if (errno != EEXIST || !strcasecmp(from, to)) return RENAME_REPLACE_FAILED;
    return rename_replace_swap(ops, from, to);
}

/* Before reading `path`: when it is missing, renames `temp` (the new file of a replace cut short), or else the copy
 * set aside, to `path`. Returns 1 when it did, 0 when there was nothing to do, -1 with errno when that rename failed.
 * An existing `path` always wins: a stale `temp` is never read. */
static inline int rename_replace_recover_with(const struct rename_replace_ops *ops, const char *path, const char *temp)
{
    if (!rename_replace_valid(ops) || !path || !temp) return 0;
    if (ops->kind(ops->user, path) != RENAME_REPLACE_NONE) return 0;
    if (ops->kind(ops->user, temp) == RENAME_REPLACE_FILE) return ops->rename_file(ops->user, temp, path) == 0 ? 1 : -1;
    char aside[RENAME_REPLACE_PATH_BYTES];
    if (!rename_replace_aside_name(aside, sizeof aside, path) || ops->kind(ops->user, aside) != RENAME_REPLACE_FILE) return 0;
    return ops->rename_file(ops->user, aside, path) == 0 ? 1 : -1;
}

static inline int rename_replace_libc_rename(void *user, const char *from, const char *to)
{
    (void)user;
    return rename(from, to);
}

static inline int rename_replace_libc_unlink(void *user, const char *path)
{
    (void)user;
    return unlink(path);
}

static inline int rename_replace_libc_kind(void *user, const char *path)
{
    (void)user;
    struct stat status;
    if (lstat(path, &status) != 0) return errno == ENOENT ? RENAME_REPLACE_NONE : RENAME_REPLACE_OTHER;
    return S_ISREG(status.st_mode) ? RENAME_REPLACE_FILE : RENAME_REPLACE_OTHER;
}

static inline const struct rename_replace_ops *rename_replace_libc(void)
{
    static const struct rename_replace_ops ops = {
        rename_replace_libc_rename, rename_replace_libc_unlink, rename_replace_libc_kind, NULL
    };
    return &ops;
}

/* rename() with the replace above, on the C library's calls: 0, or -1 with errno. */
static inline int rename_replace(const char *from, const char *to)
{
    return rename_replace_with(rename_replace_libc(), from, to) == RENAME_REPLACE_FAILED ? -1 : 0;
}

/* rename_replace_recover_with on the C library's calls. */
static inline int rename_replace_recover(const char *path, const char *temp)
{
    return rename_replace_recover_with(rename_replace_libc(), path, temp);
}

#endif
