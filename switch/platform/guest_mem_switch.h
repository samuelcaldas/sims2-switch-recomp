#ifndef SWITCH_PLATFORM_GUEST_MEM_SWITCH_H
#define SWITCH_PLATFORM_GUEST_MEM_SWITCH_H

#include <stddef.h>

#include "svc_port.h"

/*
 * Binds the Switch guest_mem backend (the functions of android/host/guest_mem.h)
 * to a svc port and a pool of backing_pages 4 KiB pages, rounded up to whole
 * SWITCH_CHUNK_BYTES chunks (backing_config.h); the default handle budget is that many chunks, at most
 * SWITCH_HANDLE_BUDGET. Call once, before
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

/*
 * 1 when every chunk touched by [addr, addr + size) is mapped right now, so committing pages there needs no new
 * kernel object; 0 for a chunk that is not mapped, a range outside the window, size 0, an unaligned range or an
 * unbound backend. Same serialization as commit (the caller holds the VM lock).
 */
int guest_mem_switch_range_is_backed(const void *addr, size_t size);

/*
 * 1 when committing pages anywhere in [addr, addr + size) would keep the live chunk count within the handle budget:
 * the chunks it touches that are not mapped yet, added to the live ones, do not exceed it (a range that is already
 * backed always fits). 0 for a range outside the window, size 0, an unaligned range or an unbound backend. Same
 * serialization as commit (the caller holds the VM lock).
 */
int guest_mem_switch_range_fits_budget(const void *addr, size_t size);

/*
 * Writes "c<window chunk>=<committed KiB>" for every mapped chunk, space separated, into out (whole entries only,
 * always NUL terminated). Returns the text length; 0 for no chunk, a NULL buffer or capacity 0.
 */
size_t guest_mem_switch_describe(char *out, size_t capacity);

/* Replaces the live-chunk budget (default SWITCH_HANDLE_BUDGET); tests inject small values. */
void guest_mem_switch_set_handle_budget(size_t chunks);

/* Private views are read through a host bounce buffer of this size: Horizon fs IPC rejects destinations in the
 * code-memory window (CodeWritable, InvalidCurrentMemory), so file data never goes straight into guest pages. */
#define GUEST_MEM_SWITCH_BOUNCE_BYTES 65536u
#include <sys/types.h>
typedef ssize_t (*guest_mem_switch_file_reader)(int fd, void *buffer, size_t length, off_t offset);
/* Replaces the file reader (default pread); NULL restores it. Tests inject a Horizon-like reader. */
void guest_mem_switch_set_file_reader(guest_mem_switch_file_reader reader);

/* Bring-up observer (point, two values); NULL (the default) disables it. */
typedef void (*guest_mem_switch_observer)(const char *point, long long first, long long second);
void guest_mem_switch_set_observer(guest_mem_switch_observer observer);

#endif
