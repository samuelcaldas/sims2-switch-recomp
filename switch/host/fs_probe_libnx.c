/* Switch-only CREATE_NEW probes (E13 console lead, docs/sot/emulator-errors-todo.md).
 * switch_fs_last_result returns the raw Horizon Result of the last failed libnx fs call (fsdevGetLastResult), so the
 * log names the exact result behind errno=EIO. switch_fs_probe_create creates one control file and removes it again;
 * it changes nothing the guest sees. Diagnostics only: not a fix. */
#include <switch.h>
#include <string.h>

#include "switch_hooks.h"

uint32_t switch_fs_last_result(void)
{
    return (uint32_t)fsdevGetLastResult();
}

/* For a name that must already exist: the create call only, never a delete, so a probe on an existing file cannot
 * remove it. */
uint32_t switch_fs_probe_create_existing(const char *host_path)
{
    FsFileSystem *fs = fsdevGetDeviceFileSystem("sdmc");
    const char *colon = host_path ? strchr(host_path, ':') : NULL;
    if (!fs || !colon) return 0xFFFFFFFFu;
    return (uint32_t)fsFsCreateFile(fs, colon + 1, 0, 0);
}

uint32_t switch_fs_probe_create(const char *host_path)
{
    FsFileSystem *fs = fsdevGetDeviceFileSystem("sdmc");
    const char *colon = host_path ? strchr(host_path, ':') : NULL;
    if (!fs || !colon) return 0xFFFFFFFFu;
    const char *fs_path = colon + 1;
    Result rc = fsFsCreateFile(fs, fs_path, 0, 0);
    if (R_SUCCEEDED(rc)) (void)fsFsDeleteFile(fs, fs_path);
    return (uint32_t)rc;
}
