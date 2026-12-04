#ifndef GUEST_MEM_H
#define GUEST_MEM_H

#include <stddef.h>
#include <stdint.h>

/* Host-neutral guest address-space primitives. Every int-returning function
 * returns 0 on success and -1 with errno set on failure. Addresses and sizes
 * must be multiples of guest_mem_page_size() and lie inside a reservation. */

typedef enum { GUEST_MEM_NONE, GUEST_MEM_R, GUEST_MEM_RW, GUEST_MEM_RX, GUEST_MEM_RWX } guest_mem_prot;

/* Reserve span bytes of PROT_NONE, no-commit-charge address space. want NULL
 * means any address; otherwise the reservation must land exactly at want.
 * Returns NULL with errno on failure (EINVAL bad args, EADDRINUSE want not
 * honoured, ENOMEM table full or host refusal). */
void *guest_mem_reserve(void *want, size_t span);

/* Make [addr, addr+size) accessible with prot. Newly committed pages read zero. */
int guest_mem_commit(void *addr, size_t size, guest_mem_prot prot);

/* Drop contents and access; the range stays reserved and reads zero once recommitted.
 * Idempotent, and also valid over file views. */
int guest_mem_decommit(void *addr, size_t size);

/* Zero committed private anonymous pages and return their memory to the host;
 * protection is unchanged, so they stay usable. Not for file views. */
int guest_mem_reset(void *addr, size_t size);

/* Give a whole reservation back to the host: addr and size must equal a
 * reserve() result. A second release of the same range fails with EINVAL. */
int guest_mem_release(void *addr, size_t size);

/* Map size bytes of fd from offset over [addr, addr+size). offset must be page aligned. */
int guest_mem_map_file(void *addr, size_t size, int fd, uint64_t offset, guest_mem_prot prot, int shared);

size_t guest_mem_page_size(void);

#endif
