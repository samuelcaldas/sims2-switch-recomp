#ifndef SWITCH_RUNTIME_SWITCH_IPC_GUARD_LIBNX_H
#define SWITCH_RUNTIME_SWITCH_IPC_GUARD_LIBNX_H

#include <stddef.h>

/* The guard itself is installed by the link: switch/Makefile passes --wrap=fsFileRead, --wrap=fsFileWrite and
 * --wrap=svcSendSyncRequest (M3 link only), and switch_ipc_guard_libnx.c defines the __wrap_ functions. */

/* "SIMS2_SWITCH_IPC_GUARD tick=T bounced=N bytes=B refused=R first_cmd=.. first_addr=.. first_size=.." for the
 * heartbeat (T = armGetSystemTick(), see ipc_guard_format). Returns the characters written (NUL excluded). */
size_t switch_ipc_guard_format(char *out, size_t capacity);

#endif
