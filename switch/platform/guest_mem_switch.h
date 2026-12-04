#ifndef SWITCH_PLATFORM_GUEST_MEM_SWITCH_H
#define SWITCH_PLATFORM_GUEST_MEM_SWITCH_H

#include <stddef.h>

#include "svc_port.h"

/*
 * Binds the Switch guest_mem backend (the functions of android/host/guest_mem.h)
 * to a svc port and a pool of backing_pages 4 KiB pages. Call once, before
 * guest_mem_reserve. The window base goes to guest_mem_reserve, not here.
 * The port's prepare_backing (if any) runs here. Returns 0, -EINVAL (NULL port, zero
 * pages), -EBUSY (already bound), -ENOMEM (pool cannot be created) or the port's
 * prepare_backing error. guest_mem_reserve(NULL, span) lets the port choose the base and
 * publishes it in g_void_guest_base (guest_base.h). Single-threaded.
 *
 * Backend decisions beyond guest_mem.h (see ADR 0002): commit of size 0 fails
 * with EINVAL; commit over an already committed page fails with EEXIST and
 * changes nothing; a failed commit rolls back and reports ENOMEM; release of
 * a reservation that still has committed pages fails with EBUSY; a read of a
 * decommitted page faults on Horizon, so zero is guaranteed only after recommit.
 */
int guest_mem_switch_bind(const struct svc_port *port, size_t backing_pages);

#endif
