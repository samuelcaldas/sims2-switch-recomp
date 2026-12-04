/* Switch compat: POSIX functions the pinned newlib declares but does not define (M3 link-time RED, ADR 0004).
 * Defined under their libc names, so host code needs no redirect. Semantic decisions:
 * - pread/pwrite seek, transfer and restore the offset under one process-wide mutex. They are atomic only
 *   against each other: a concurrent read/write on the same descriptor can still observe the moved offset.
 * - dirfd/fstatat/unlinkat have no directory descriptor to use on this libc and fail with EOPNOTSUPP, so the
 *   shader-cache trim in d3d9_shader.c skips its entries (it only frees disk space).
 * - utimensat/futimens fail with ENOSYS (file times are not preserved; callers ignore the result). */
#include <errno.h>
#include <malloc.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <dirent.h>

#include "compat_seams.h"

#define PAUSE_SLEEP_NS (1000LL * 1000 * 1000)

typedef ssize_t (*OffsetTransfer)(int, void *, size_t);

static pthread_mutex_t offset_lock = PTHREAD_MUTEX_INITIALIZER;

static ssize_t transfer_at(OffsetTransfer transfer, int descriptor, void *buffer, size_t length, off_t offset)
{
    off_t saved = lseek(descriptor, 0, SEEK_CUR);
    ssize_t moved;
    if (offset < 0) {
        errno = EINVAL;
        return -1;
    }
    if (saved < 0 || lseek(descriptor, offset, SEEK_SET) < 0)
        return -1;
    moved = transfer(descriptor, buffer, length);
    int saved_errno = errno;
    lseek(descriptor, saved, SEEK_SET);
    errno = saved_errno;
    return moved;
}

static ssize_t locked_transfer_at(OffsetTransfer transfer, int descriptor, void *buffer, size_t length, off_t offset)
{
    pthread_mutex_lock(&offset_lock);
    ssize_t moved = transfer_at(transfer, descriptor, buffer, length, offset);
    pthread_mutex_unlock(&offset_lock);
    return moved;
}

static ssize_t read_into(int descriptor, void *buffer, size_t length)
{
    return read(descriptor, buffer, length);
}

static ssize_t write_from(int descriptor, void *buffer, size_t length)
{
    return write(descriptor, buffer, length);
}

ssize_t pread(int descriptor, void *buffer, size_t length, off_t offset)
{
    return locked_transfer_at(read_into, descriptor, buffer, length, offset);
}

ssize_t pwrite(int descriptor, const void *buffer, size_t length, off_t offset)
{
    return locked_transfer_at(write_from, descriptor, (void *)buffer, length, offset);
}

int posix_memalign(void **result, size_t alignment, size_t length)
{
    if (alignment < sizeof(void *) || (alignment & (alignment - 1)) != 0)
        return EINVAL;
    void *block = memalign(alignment, length);
    if (block == NULL)
        return ENOMEM;
    *result = block;
    return 0;
}

int pause(void)
{
    compat_sleep_ns(PAUSE_SLEEP_NS);
    errno = EINTR;
    return -1;
}

int dirfd(DIR *directory)
{
    (void)directory;
    errno = EOPNOTSUPP;
    return -1;
}

int fstatat(int directory, const char *path, struct stat *status, int flags)
{
    (void)directory, (void)path, (void)status, (void)flags;
    errno = EOPNOTSUPP;
    return -1;
}

int unlinkat(int directory, const char *path, int flags)
{
    (void)directory, (void)path, (void)flags;
    errno = EOPNOTSUPP;
    return -1;
}

int utimensat(int directory, const char *path, const struct timespec times[2], int flags)
{
    (void)directory, (void)path, (void)times, (void)flags;
    errno = ENOSYS;
    return -1;
}

int futimens(int descriptor, const struct timespec times[2])
{
    (void)descriptor, (void)times;
    errno = ENOSYS;
    return -1;
}
