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
    /* One code-memory object (one kernel handle) per call. The backend passes whole chunks:
     * SWITCH_CHUNK_BYTES at a chunk-aligned address (backing_config.h). */
    int (*map_pages)(void *address, size_t size);   /* svcCreateCodeMemory + svcControlCodeMemory(MapOwner) */
    int (*unmap_pages)(void *address, size_t size); /* svcControlCodeMemory(UnmapOwner) + svcCloseHandle */
    int (*set_rw)(void *address, size_t size);      /* svcSetMemoryPermission; only if the probe shows non-RW pages */
    /* Optional (NULL = none needed): provides backing for at most pages 4 KiB pages. Called by bind. */
    int (*prepare_backing)(size_t pages);
    /* Optional (NULL = no log): backend diagnostics such as "SVC_FAIL handle budget". */
    void (*log_line)(const char *line);
};

typedef void (*svc_marker_sink_fn)(const char *line);
void svc_port_set_marker_sink(svc_marker_sink_fn fn);
void svc_port_emit_marker(const char *line);

#endif
