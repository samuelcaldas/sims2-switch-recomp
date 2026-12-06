#ifndef SWITCH_RUNTIME_SWITCH_IPC_GUARD_H
#define SWITCH_RUNTIME_SWITCH_IPC_GUARD_H

#include <stddef.h>
#include <stdint.h>

/*
 * Horizon maps the A/B/W buffers of an IPC request into the server. The guest window is code memory
 * (state CodeOut, no IPC permission), so a request that names a window address fails in the server's
 * receive. libnx puts fsp-srv in a domain, so every file read and write of this process is received by
 * fs_mitm (ams.mitm), which aborts when that receive fails and its wait is then cancelled (ADR 0004,
 * docs/superpowers/specs/2026-12-06-fs-ipc-buffer-guard-design.md).
 *
 * This module is the pure part of the guard: it decides whether a buffer touches the window, moves file
 * data through a host bounce buffer in bounded steps, and counts what happened. The libnx glue that wraps
 * fsFileRead, fsFileWrite and svcSendSyncRequest is switch_ipc_guard_libnx.c.
 */

#define IPC_GUARD_BOUNCE_BYTES 65536u
/* MAKERESULT(Module_Kernel, 106): what the kernel itself answers for an unmappable IPC buffer. */
#define IPC_GUARD_RESULT_INVALID_CURRENT_MEMORY 0xD401u
/* MAKERESULT(Module_Libnx, LibnxError_BadInput). */
#define IPC_GUARD_RESULT_BAD_ARGUMENT 0x1759u

struct ipc_guard_window {
    uintptr_t base;
    size_t span;
};

/* 1 when any byte of [address, address + length) lies inside the window. 0 for a NULL or unset window
 * (span 0) and for length 0. A length that would wrap the address space is clamped, never wrapped. */
int ipc_guard_overlaps(const struct ipc_guard_window *window, const void *address, uint64_t length);

/* One transfer step: returns 0 or a Horizon result. A read reports the bytes it produced (may be short). */
typedef uint32_t (*ipc_guard_read_fn)(void *context, int64_t offset, void *buffer, uint64_t length,
                                      uint64_t *transferred);
typedef uint32_t (*ipc_guard_write_fn)(void *context, int64_t offset, const void *buffer, uint64_t length);

/*
 * Reads length bytes at offset into destination, one bounce-sized step at a time (read only ever sees
 * bounce). Stops after a short step (end of file). *transferred is always set to the bytes copied into
 * destination, also when a later step fails. Returns 0, the failing step's result, or
 * IPC_GUARD_RESULT_BAD_ARGUMENT (no bounce, negative offset, offset + length beyond INT64_MAX) without
 * calling read.
 */
uint32_t ipc_guard_read(ipc_guard_read_fn read, void *context, void *bounce, size_t bounce_bytes,
                        int64_t offset, void *destination, uint64_t length, uint64_t *transferred);

/* Writes length bytes at offset from source through bounce; same rules as ipc_guard_read, no short steps. */
uint32_t ipc_guard_write(ipc_guard_write_fn write, void *context, void *bounce, size_t bounce_bytes,
                         int64_t offset, const void *source, uint64_t length);

/* Counters, updated with relaxed atomics from any thread. The first_* fields keep the first refusal. */
struct ipc_guard_stats {
    uint64_t bounced_calls;
    uint64_t bounced_bytes;
    uint64_t refused_calls;
    uint64_t first_refused_command;
    uint64_t first_refused_address;
    uint64_t first_refused_size;
};

void ipc_guard_note_bounced(struct ipc_guard_stats *stats, uint64_t bytes);
void ipc_guard_note_refused(struct ipc_guard_stats *stats, uint32_t command, uint64_t address, uint64_t size);

/* "SIMS2_SWITCH_IPC_GUARD tick=T bounced=N bytes=B refused=R first_cmd=0x.. first_addr=0x.. first_size=0x..".
 * tick is the caller's system tick (19.2 MHz): the Atmosphere fatal report identifier, which is also the report
 * file name, is the same counter, so the last logged tick dates the abort relative to this line.
 * Returns the characters written (NUL excluded, truncated to capacity - 1); 0 for NULL or capacity 0. */
size_t ipc_guard_format(char *out, size_t capacity, const struct ipc_guard_stats *stats, uint64_t tick);

#endif
