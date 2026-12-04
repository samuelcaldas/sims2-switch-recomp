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
    /* want NULL: the port picks a base inside a legal region (runtime choice, see ADR 0002). */
    int (*reserve_va)(void *want, size_t span, void **out_base);
    int (*release_va)(void *base, size_t span);
    int (*map_pages)(void *address, size_t size);   /* svcCreateCodeMemory + svcControlCodeMemory(MapOwner) */
    int (*unmap_pages)(void *address, size_t size); /* svcControlCodeMemory(UnmapOwner) + svcCloseHandle */
    int (*set_rw)(void *address, size_t size);      /* svcSetMemoryPermission; only if the probe shows non-RW pages */
    /* Optional (NULL = none needed): provides backing for at most pages 4 KiB pages. Called by bind. */
    int (*prepare_backing)(size_t pages);
};

#endif
