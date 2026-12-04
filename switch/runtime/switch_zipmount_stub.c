/* Switch runtime: zipmount is Android launcher code (a ZIP mounted by the Java launcher). The Switch game reads
 * plain files under sdmc:, so every zip mount is absent: zm_from_env returns NULL and zip_files.c never
 * dereferences a mount. The remaining entry points are never reached with a NULL mount and fail loudly. */
#include "../../android/launcher/native/zipmount.h"

#include <errno.h>

zm_mount *zm_open(int fd, const char *index_path, const char *sidecar)
{
    (void)fd, (void)index_path, (void)sidecar;
    return NULL;
}

zm_mount *zm_from_env(const char *part)
{
    (void)part;
    return NULL;
}

void zm_close(zm_mount *mount)
{
    (void)mount;
}

const zm_entry *zm_find(const zm_mount *mount, const char *path)
{
    (void)mount, (void)path;
    return NULL;
}

long long zm_pread(const zm_mount *mount, const zm_entry *entry, void *buffer, size_t size, uint64_t at)
{
    (void)mount, (void)entry, (void)buffer, (void)size, (void)at;
    errno = ENOSYS;
    return -1;
}

int zm_sidecar_path(const zm_mount *mount, const zm_entry *entry, char *out, size_t size)
{
    (void)mount, (void)entry, (void)out, (void)size;
    return -1;
}

void *zm_map(const zm_mount *mount, const zm_entry *entry, uint64_t at, size_t size, void **base, size_t *length)
{
    (void)mount, (void)entry, (void)at, (void)size, (void)base, (void)length;
    errno = ENOSYS;
    return NULL;
}

int zm_list(const zm_mount *mount, const char *folder, int (*visit)(const zm_entry *entry, void *user), void *user)
{
    (void)mount, (void)folder, (void)visit, (void)user;
    return 0;
}

size_t zm_count(const zm_mount *mount)
{
    (void)mount;
    return 0;
}
