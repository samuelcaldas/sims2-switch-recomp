#ifndef SWITCH_PLATFORM_SVC_PORT_H
#define SWITCH_PLATFORM_SVC_PORT_H

#include <stddef.h>

/*
 * Narrow seam between the portable guest_mem backend and Horizon. On device
 * the functions wrap libnx and svc calls; host tests supply a fake. Every
 * function returns 0 or a negative errno. Addresses and sizes are page
 * aligned by the caller.
 */
struct svc_port {
    int (*reserve_va)(void *want, size_t span, void **out_base); /* libnx bookkeeping */
    int (*release_va)(void *base, size_t span);
    int (*map_pages)(void *address, size_t size);   /* svcMapPhysicalMemory */
    int (*unmap_pages)(void *address, size_t size); /* svcUnmapPhysicalMemory */
    int (*set_rw)(void *address, size_t size);      /* svcSetMemoryPermission; only if the probe shows non-RW pages */
};

#endif
