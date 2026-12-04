/* libnx adapter for struct svc_port. The only file that includes libnx headers. */
#include "svc_port_libnx.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>

enum { LOG_LINE_CAPACITY = 96 };

static VirtmemReservation *window_reservation;
static void (*log_sink)(const char *);

static void debug_string_log(const char *line)
{
    svcOutputDebugString(line, strlen(line));
}

void svc_port_libnx_set_log(void (*log_line)(const char *))
{
    log_sink = log_line;
}

static int fail_with_log(const char *operation, Result result)
{
    char line[LOG_LINE_CAPACITY];
    void (*sink)(const char *) = log_sink ? log_sink : debug_string_log;

    snprintf(line, sizeof line, "SVC_FAIL %s result=0x%x", operation, (unsigned)R_VALUE(result));
    sink(line);
    return -EIO;
}

static int check_result(const char *operation, Result result)
{
    if (R_FAILED(result))
        return fail_with_log(operation, result);
    return 0;
}

static int reserve_va(void *want, size_t span, void **out_base)
{
    VirtmemReservation *reservation;

    if (want == NULL || span == 0 || out_base == NULL)
        return -EINVAL;
    if (window_reservation != NULL)
        return -EBUSY;
    virtmemLock();
    reservation = virtmemAddReservation(want, span);
    virtmemUnlock();
    if (reservation == NULL)
        return fail_with_log("virtmemAddReservation", 0);
    window_reservation = reservation;
    *out_base = want;
    return 0;
}

static int release_va(void *base, size_t span)
{
    (void)base;
    (void)span;
    if (window_reservation == NULL)
        return -EINVAL;
    virtmemLock();
    virtmemRemoveReservation(window_reservation);
    virtmemUnlock();
    window_reservation = NULL;
    return 0;
}

static int map_pages(void *address, size_t size)
{
    return check_result("svcMapPhysicalMemory", svcMapPhysicalMemory(address, size));
}

static int unmap_pages(void *address, size_t size)
{
    return check_result("svcUnmapPhysicalMemory", svcUnmapPhysicalMemory(address, size));
}

static int set_rw(void *address, size_t size)
{
    return check_result("svcSetMemoryPermission",
                        svcSetMemoryPermission(address, size, Perm_Rw));
}

static const struct svc_port libnx_port = {
    reserve_va, release_va, map_pages, unmap_pages, set_rw,
};

const struct svc_port *svc_port_libnx(void)
{
    return &libnx_port;
}
