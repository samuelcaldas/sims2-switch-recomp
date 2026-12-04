#ifndef SWITCH_PLATFORM_GUEST_MEM_SWITCH_H
#define SWITCH_PLATFORM_GUEST_MEM_SWITCH_H

#include <stddef.h>

#include "svc_port.h"

/*
 * Binds the Switch guest_mem backend (the functions of android/host/guest_mem.h)
 * to a svc port and a pool of backing_pages 4 KiB pages, rounded up to whole
 * SWITCH_CHUNK_BYTES chunks (backing_config.h). Call once, before
 * guest_mem_reserve. The window base goes to guest_mem_reserve, not here.
 * The port's prepare_backing (if any) runs here. Returns 0, -EINVAL (NULL port, zero
 * pages), -EBUSY (already bound), -ENOMEM (pool cannot be created) or the port's
 * prepare_backing error. guest_mem_reserve(NULL, span) lets the port choose the base and
 * publishes it in g_void_guest_base (guest_base.h). Single-threaded.
 *
 * Backend decisions beyond guest_mem.h (ADR 0002, ADR 0004): commit of size 0
 * fails with EINVAL; commit keeps the contents of committed pages and zero-fills
 * new ones; a failed commit rolls back its own chunks and reports ENOMEM (also
 * when more than the handle budget of chunks would be live); the window base
 * must be SWITCH_CHUNK_BYTES aligned (EINVAL); decommit and reset return memory
 * only for chunks left without committed pages or fully covered (contract
 * deviation, PENDING OWNER); release of a reservation that still has mapped
 * chunks fails with EBUSY; a read of a decommitted page may fault on Horizon,
 * so zero is guaranteed only after recommit.
 */
int guest_mem_switch_bind(const struct svc_port *port, size_t backing_pages);

/* Live and peak count of mapped chunks (one kernel handle each). */
struct backing_stats {
    size_t live_chunks;
    size_t peak_chunks;
};

/* Fills out; returns 0 or -EINVAL for NULL. */
int guest_mem_switch_stats(struct backing_stats *out);

/* Replaces the live-chunk budget (default SWITCH_HANDLE_BUDGET); tests inject small values. */
void guest_mem_switch_set_handle_budget(size_t chunks);

/* Bring-up observer (point, two values); NULL (the default) disables it. */
typedef void (*guest_mem_switch_observer)(const char *point, long long first, long long second);
void guest_mem_switch_set_observer(guest_mem_switch_observer observer);

#endif
