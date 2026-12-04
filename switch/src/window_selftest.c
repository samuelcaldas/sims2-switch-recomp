/* Window self-test: drives guest_mem over the svc port and the generated-code exerciser. */
#include "window_selftest.h"

#include <stdio.h>

#include "../../android/host/guest_mem.h"
#include "../platform/guest_mem_switch.h"

#define WINDOW_SPAN_BYTES (4ull << 30)
#define PAGE_BYTES 4096u
#define TEST_PAGES 4u
#define TEST_BYTES (TEST_PAGES * PAGE_BYTES)
#define FNV_OFFSET 0xcbf29ce484222325ull
#define FNV_PRIME 0x100000001b3ull
#define OK_PREFIX "SIMS2_SWITCH_WINDOW_OK "
#define FAIL_PREFIX "SIMS2_SWITCH_WINDOW_FAIL "
#define LINE_CAPACITY 96

struct run_context {
    const struct selftest_deps *deps;
    uint8_t *base;
    uint64_t checksum;
};

struct stage {
    const char *name;
    int (*run)(struct run_context *context);
};

uint64_t window_checksum(const uint8_t *data, size_t length)
{
    uint64_t hash = FNV_OFFSET;
    for (size_t index = 0; index < length; index++)
        hash = (hash ^ data[index]) * FNV_PRIME;
    return hash;
}

static uint64_t byte_sum(const uint8_t *data, size_t length)
{
    uint64_t sum = 0;
    for (size_t index = 0; index < length; index++)
        sum += data[index];
    return sum;
}

static int check_all_zero(const uint8_t *data)
{
    for (size_t index = 0; index < TEST_BYTES; index++)
        if (data[index] != 0)
            return -1;
    return 0;
}

static int stage_bind(struct run_context *context)
{
    return guest_mem_switch_bind(context->deps->port, TEST_PAGES);
}

static int stage_reserve(struct run_context *context)
{
    context->base = guest_mem_reserve((void *)(uintptr_t)WINDOW_BASE, WINDOW_SPAN_BYTES);
    return context->base == NULL ? -1 : 0;
}

static int stage_commit(struct run_context *context)
{
    return guest_mem_commit(context->base, TEST_BYTES, GUEST_MEM_RW);
}

static int stage_decommit(struct run_context *context)
{
    return guest_mem_decommit(context->base, TEST_BYTES);
}

static int stage_reset(struct run_context *context)
{
    return guest_mem_reset(context->base, TEST_BYTES);
}

static int stage_release(struct run_context *context)
{
    return guest_mem_release(context->base, WINDOW_SPAN_BYTES);
}

static int stage_zero(struct run_context *context)
{
    return check_all_zero(context->base);
}

/* Writes through the generated-code addressing path; guest address 0 is WINDOW_BASE. */
static int fill_and_read_back(struct run_context *context, uint64_t *checksum)
{
    uint64_t sum = context->deps->fill_and_sum(0, TEST_BYTES);
    if (sum != byte_sum(context->base, TEST_BYTES))
        return -1;
    *checksum = window_checksum(context->base, TEST_BYTES);
    return 0;
}

static int stage_fill(struct run_context *context)
{
    return fill_and_read_back(context, &context->checksum);
}

static int stage_refill(struct run_context *context)
{
    uint64_t checksum = 0;
    if (fill_and_read_back(context, &checksum) != 0)
        return -1;
    return checksum == context->checksum ? 0 : -1;
}

static const struct stage STAGES[] = {
    {"bind", stage_bind}, {"reserve", stage_reserve}, {"commit", stage_commit},
    {"fill", stage_fill}, {"decommit", stage_decommit}, {"recommit", stage_commit},
    {"zero_after_recommit", stage_zero}, {"refill", stage_refill}, {"reset", stage_reset},
    {"zero_after_reset", stage_zero}, {"final_decommit", stage_decommit}, {"release", stage_release},
};
#define STAGE_COUNT (sizeof STAGES / sizeof STAGES[0])

const char *window_selftest_stage_name(int stage_code)
{
    if (stage_code < 1 || (size_t)stage_code > STAGE_COUNT)
        return "unknown";
    return STAGES[stage_code - 1].name;
}

int window_selftest_run(const struct selftest_deps *deps)
{
    struct run_context context = {deps, NULL, 0};
    char line[LINE_CAPACITY];
    for (size_t index = 0; index < STAGE_COUNT; index++) {
        if (STAGES[index].run(&context) == 0)
            continue;
        snprintf(line, sizeof line, FAIL_PREFIX "%s", STAGES[index].name);
        deps->emit_line(line);
        return (int)index + 1;
    }
    snprintf(line, sizeof line, OK_PREFIX "%016llx", (unsigned long long)context.checksum);
    deps->emit_line(line);
    return 0;
}
