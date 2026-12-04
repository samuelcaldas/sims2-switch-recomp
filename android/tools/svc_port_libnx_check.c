/* Host test for svc_port_libnx.c against the libnx stub. */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "svc_port_libnx.h"
#include <switch.h>

Result stub_map_result, stub_unmap_result, stub_permission_result;
int stub_reservation_available = 1;
int stub_debug_string_calls;

static int reservation_token;
static char captured[256];
static int captured_count;

void virtmemLock(void) {}
void virtmemUnlock(void) {}
VirtmemReservation *virtmemAddReservation(void *mem, size_t size)
{
    (void)mem; (void)size;
    return stub_reservation_available ? (VirtmemReservation *)&reservation_token : NULL;
}
void virtmemRemoveReservation(VirtmemReservation *reservation) { (void)reservation; }
Result svcMapPhysicalMemory(void *address, u64 size) { (void)address; (void)size; return stub_map_result; }
Result svcUnmapPhysicalMemory(void *address, u64 size) { (void)address; (void)size; return stub_unmap_result; }
Result svcSetMemoryPermission(void *address, u64 size, u32 permission)
{
    (void)address; (void)size; (void)permission;
    return stub_permission_result;
}
Result svcOutputDebugString(const char *text, u64 size) { (void)text; (void)size; stub_debug_string_calls++; return 0; }

static void capture_line(const char *line)
{
    captured_count++;
    snprintf(captured, sizeof captured, "%s", line);
}

static void test_map_failure_logged_once(void)
{
    const struct svc_port *port = svc_port_libnx();
    stub_map_result = 0xfa01;
    captured_count = 0;
    assert(port->map_pages((void *)0x1000, 4096) == -EIO);
    assert(captured_count == 1);
    assert(strstr(captured, "svcMapPhysicalMemory") != NULL);
    assert(strstr(captured, "0xfa01") != NULL);
    stub_map_result = 0;
}

static void test_success_logs_nothing(void)
{
    const struct svc_port *port = svc_port_libnx();
    captured_count = 0;
    assert(port->map_pages((void *)0x1000, 4096) == 0);
    assert(port->unmap_pages((void *)0x1000, 4096) == 0);
    assert(port->set_rw((void *)0x1000, 4096) == 0);
    assert(captured_count == 0);
}

static void test_other_failures_named(void)
{
    const struct svc_port *port = svc_port_libnx();
    stub_unmap_result = 0x1234;
    stub_permission_result = 0x5678;
    captured_count = 0;
    assert(port->unmap_pages((void *)0x1000, 4096) == -EIO);
    assert(strstr(captured, "svcUnmapPhysicalMemory") && strstr(captured, "0x1234"));
    assert(port->set_rw((void *)0x1000, 4096) == -EIO);
    assert(strstr(captured, "svcSetMemoryPermission") && strstr(captured, "0x5678"));
    assert(captured_count == 2);
    stub_unmap_result = stub_permission_result = 0;
}

static void test_single_reservation(void)
{
    const struct svc_port *port = svc_port_libnx();
    void *base = NULL;
    assert(port->reserve_va((void *)0x2000000000ull, 1 << 20, &base) == 0);
    assert(base == (void *)0x2000000000ull);
    assert(port->reserve_va((void *)0x3000000000ull, 1 << 20, &base) == -EBUSY);
    assert(port->release_va(base, 1 << 20) == 0);
    assert(port->release_va(base, 1 << 20) == -EINVAL);
    stub_reservation_available = 0;
    captured_count = 0;
    assert(port->reserve_va((void *)0x2000000000ull, 1 << 20, &base) == -EIO);
    assert(captured_count == 1 && strstr(captured, "virtmemAddReservation"));
    stub_reservation_available = 1;
    assert(port->reserve_va((void *)0x2000000000ull, 1 << 20, &base) == 0);
    assert(port->release_va(base, 1 << 20) == 0);
}

static void test_default_sink_is_debug_string(void)
{
    const struct svc_port *port = svc_port_libnx();
    svc_port_libnx_set_log(NULL);
    stub_map_result = 0x1;
    assert(port->map_pages((void *)0x1000, 4096) == -EIO);
    assert(stub_debug_string_calls == 1);
    stub_map_result = 0;
}

int main(void)
{
    svc_port_libnx_set_log(capture_line);
    test_map_failure_logged_once();
    test_success_logs_nothing();
    test_other_failures_named();
    test_single_reservation();
    test_default_sink_is_debug_string();
    puts("svc_port_libnx checks passed");
    return 0;
}
