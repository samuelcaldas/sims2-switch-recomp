#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../host/gfx_live.h"

#define NS 1000000000ull
struct fake_value { const char *name; uint32_t value; };
struct fake {
    bool available, clamp_shadows;
    unsigned begin_calls, get_calls, set_calls, commit_calls, end_calls, log_count, value_count;
    struct fake_value values[4];
    char logs[32][256];
    char calls[128];
    unsigned call_count;
};

static void fake_call(struct fake *f, char call)
{
    if (f->call_count < sizeof f->calls - 1) f->calls[f->call_count++] = call;
}

static void fake_init(struct fake *f)
{
    *f = (struct fake){.available = true, .value_count = 2,
        .values = {{"Shadows",3},{"EffectsQuality",2}}};
}

static bool fake_begin(void *context)
{
    struct fake *f = context; ++f->begin_calls; fake_call(f, 'B'); return f->available;
}

static int fake_slot(struct fake *f, const char *name)
{
    for (unsigned i = 0; i < f->value_count; ++i) if (!strcmp(f->values[i].name, name)) return (int)i;
    return -1;
}

static bool fake_get(void *context, const char *name, uint32_t *value)
{
    struct fake *f = context; int slot = fake_slot(f, name); ++f->get_calls; fake_call(f, 'G');
    if (slot < 0) return false;
    *value = f->values[slot].value; return true;
}

static void fake_set(void *context, const char *name, uint32_t value)
{
    struct fake *f = context; int slot = fake_slot(f, name); ++f->set_calls; fake_call(f, 'S');
    if (slot >= 0) f->values[slot].value = f->clamp_shadows && !strcmp(name, "Shadows") && value == 3 ? 2 : value;
}

static void fake_commit(void *context) { struct fake *f = context; ++f->commit_calls; fake_call(f, 'C'); }
static void fake_end(void *context) { struct fake *f = context; ++f->end_calls; fake_call(f, 'E'); }

static void fake_log(void *context, const char *line)
{
    struct fake *f = context;
    if (f->log_count < 32) snprintf(f->logs[f->log_count++], sizeof f->logs[0], "%s", line);
}

static struct gfx_port fake_port(struct fake *f)
{
    return (struct gfx_port){f, fake_begin, fake_get, fake_set, fake_commit, fake_end, fake_log};
}

static struct gfx_request one(const char *source, const char *name, uint32_t value)
{
    struct gfx_request r = {.mode = "docked", .source = source, .count = 1};
    r.wanted[0] = (struct gfx_wanted){name, value}; return r;
}

static unsigned lines_with(const struct fake *f, const char *part)
{
    unsigned found = 0;
    for (unsigned i = 0; i < f->log_count; ++i) found += strstr(f->logs[i], part) != NULL;
    return found;
}

static void nothing_before_ready(void)
{
    struct fake f; struct gfx_live s; fake_init(&f); struct gfx_port p = fake_port(&f);
    struct gfx_request r = one("boot", "Shadows", 2); gfx_live_init(&s, true); gfx_live_request(&s, &r);
    gfx_live_tick(&s, false, 0, &p);
    assert(!f.begin_calls && !f.get_calls && !f.set_calls && !f.log_count);
}

static void ready_never_goes_back(void)
{
    struct fake f; struct gfx_live s; fake_init(&f); struct gfx_port p = fake_port(&f);
    gfx_live_init(&s, true); gfx_live_tick(&s, true, 0, &p);
    struct gfx_request r = one("dock", "Shadows", 2); gfx_live_request(&s, &r);
    gfx_live_tick(&s, false, 1, &p); assert(f.set_calls == 1);
}

static void first_ready_tick_applies(void)
{
    struct fake f; struct gfx_live s; fake_init(&f); struct gfx_port p = fake_port(&f);
    struct gfx_request r = one("boot", "Shadows", 2); gfx_live_init(&s, true); gfx_live_request(&s, &r);
    gfx_live_tick(&s, true, 0, &p);
    assert(f.set_calls == 1 && f.commit_calls == 1 && f.end_calls == 1);
    assert(f.call_count == 6 && !memcmp(f.calls, "BGSCGE", 6));
    assert(!strcmp(f.logs[0], "SIMS2_SWITCH_GFX applied mode=docked source=boot changed=Shadows:3>2 same=0 unknown=0 verify=ok"));
}

static void request_naming_nothing_logs_nothing(void)
{
    struct fake f; struct gfx_live s; fake_init(&f); struct gfx_port p = fake_port(&f);
    struct gfx_request r = {.mode = "docked", .source = "boot"}; gfx_live_init(&s, true);
    gfx_live_request(&s, &r); gfx_live_tick(&s, true, 0, &p);
    assert(!f.begin_calls && !f.log_count);
}

static void unchanged_values_get_no_set(void)
{
    struct fake f; struct gfx_live s; fake_init(&f); struct gfx_port p = fake_port(&f);
    struct gfx_request r = one("boot", "Shadows", 3); gfx_live_init(&s, true); gfx_live_request(&s, &r);
    gfx_live_tick(&s, true, 0, &p);
    assert(!f.set_calls && !f.commit_calls && strstr(f.logs[0], "changed=none") != NULL);
}

static void unknown_names_are_skipped_and_logged_once(void)
{
    struct fake f; struct gfx_live s; fake_init(&f); struct gfx_port p = fake_port(&f);
    struct gfx_request r = one("boot", "NoSuchOption", 1); gfx_live_init(&s, true);
    gfx_live_request(&s, &r); gfx_live_tick(&s, true, 0, &p);
    gfx_live_request(&s, &r); gfx_live_tick(&s, false, 1, &p);
    assert(!f.set_calls && lines_with(&f, "unknown option=NoSuchOption") == 1);
    assert(lines_with(&f, "unknown=1") == 2);
}

static void read_back_mismatch_is_reported_once(void)
{
    struct fake f; struct gfx_live s; fake_init(&f); f.values[0].value = 1; f.clamp_shadows = true;
    struct gfx_port p = fake_port(&f); struct gfx_request r = one("boot", "Shadows", 3);
    gfx_live_init(&s, true); gfx_live_request(&s, &r); gfx_live_tick(&s, true, 0, &p);
    gfx_live_tick(&s, true, 1, &p);
    assert(f.set_calls == 1 && lines_with(&f, "verify=mismatch:Shadows(want 3 got 2)") == 1);
}

static void failing_manager_retries_once_per_second(void)
{
    struct fake f; struct gfx_live s; fake_init(&f); f.available = false; struct gfx_port p = fake_port(&f);
    struct gfx_request r = one("boot", "Shadows", 2); gfx_live_init(&s, true); gfx_live_request(&s, &r);
    gfx_live_tick(&s, true, 0, &p); gfx_live_tick(&s, true, NS / 2, &p); gfx_live_tick(&s, true, NS - 1, &p);
    assert(f.begin_calls == 1); gfx_live_tick(&s, true, NS, &p); assert(f.begin_calls == 2);
    f.available = true; gfx_live_tick(&s, true, 2 * NS, &p);
    assert(f.set_calls == 1 && lines_with(&f, "waiting reason=manager") == 1);
}

static void two_requests_before_a_tick_apply_the_last(void)
{
    struct fake f; struct gfx_live s; fake_init(&f); struct gfx_port p = fake_port(&f);
    struct gfx_request first = one("dock", "Shadows", 2), last = one("dock", "Shadows", 1);
    gfx_live_init(&s, true); gfx_live_request(&s, &first); gfx_live_request(&s, &last);
    gfx_live_tick(&s, true, 0, &p); assert(f.values[0].value == 1 && f.set_calls == 1);
}

static void graphics_live_false_applies_boot_and_drops_dock(void)
{
    struct fake f; struct gfx_live s; fake_init(&f); struct gfx_port p = fake_port(&f);
    struct gfx_request r = one("boot", "Shadows", 2); gfx_live_init(&s, false); gfx_live_request(&s, &r);
    gfx_live_tick(&s, true, 0, &p); r = one("dock", "Shadows", 1); gfx_live_request(&s, &r);
    gfx_live_tick(&s, true, 1, &p); r = one("flip", "Shadows", 1); gfx_live_request(&s, &r);
    gfx_live_tick(&s, true, 2, &p);
    assert(f.set_calls == 1 && lines_with(&f, "dropped source=dock") == 1 && lines_with(&f, "dropped source=flip") == 1);
}

static void flip_due(void)
{
    uint64_t last = 0;
    assert(!gfx_flip_due(&last, 0, 20));
    assert(gfx_flip_due(&last, 20 * NS, 20) && !gfx_flip_due(&last, 20 * NS, 20));
    assert(!gfx_flip_due(&last, 30 * NS, 0));
}

int main(void)
{
    nothing_before_ready(); ready_never_goes_back(); first_ready_tick_applies();
    request_naming_nothing_logs_nothing(); unchanged_values_get_no_set();
    unknown_names_are_skipped_and_logged_once(); read_back_mismatch_is_reported_once();
    failing_manager_retries_once_per_second(); two_requests_before_a_tick_apply_the_last();
    graphics_live_false_applies_boot_and_drops_dock(); flip_due();
    puts("gfx_live checks passed"); return 0;
}
