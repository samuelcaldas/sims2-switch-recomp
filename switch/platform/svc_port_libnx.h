#ifndef SWITCH_PLATFORM_SVC_PORT_LIBNX_H
#define SWITCH_PLATFORM_SVC_PORT_LIBNX_H

#include "svc_port.h"

/* Port backed by libnx. Failures are logged (operation + raw Result) then returned as -EIO. */
const struct svc_port *svc_port_libnx(void);

/* Replace the log sink (default: svcOutputDebugString). NULL restores the default. */
void svc_port_libnx_set_log(void (*log_line)(const char *));

#endif
