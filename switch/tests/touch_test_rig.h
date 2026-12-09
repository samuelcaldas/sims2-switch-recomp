/* Shared fixture for touch recogniser checks: a scripted fake world, a recording sink and a
 * frame builder. View 1000x500 px, density 1.0 (so dp thresholds equal pixels), game size equal
 * to the view (scale 1). Regions give the hit kind of a rectangle in normalised coordinates. */
#ifndef SWITCH_TESTS_TOUCH_TEST_RIG_H
#define SWITCH_TESTS_TOUCH_TEST_RIG_H

#include <string.h>

#pragma GCC diagnostic ignored "-Wunused-function"

#include "check_support.h"
#include "touch_recognizer.h"

#define RIG_W 1000.0f
#define RIG_H 500.0f
#define RIG_LOG 256
#define RIG_REGIONS 8

struct rig_region {
    float x0, y0, x1, y1;
    uint32_t kind;
};

struct rig {
    uint32_t context;
    uint64_t tool, epoch, owner;
    bool rewards, scroll_accepted, pick_null;
    struct rig_region regions[RIG_REGIONS];
    int region_count;
    uint32_t default_kind;
    int target_count;
    unsigned hit_calls; /* how often the recogniser asked what is under a point */
    struct touch_world_target targets[3];
    bool confirm_result;
    struct touch_event log[RIG_LOG];
    int log_count;
    struct touch_recognizer recognizer;
    struct input_frame frame;
    uint64_t now;
};

static uint32_t rig_kind_at(const struct rig *rig, float x, float y)
{
    for (int index = 0; index < rig->region_count; ++index) {
        const struct rig_region *region = &rig->regions[index];
        if (x >= region->x0 && x <= region->x1 && y >= region->y0 && y <= region->y1)
            return region->kind;
    }
    return rig->default_kind;
}

static uint32_t world_context(void *user) { return ((struct rig *)user)->context; }
static uint64_t world_tool(void *user) { return ((struct rig *)user)->tool; }
static uint64_t world_size(void *user) { (void)user; return (uint64_t)500 << 32 | 1000u; }
static uint64_t world_epoch(void *user) { return ((struct rig *)user)->epoch; }
static uint64_t world_owner(void *user) { return ((struct rig *)user)->owner; }
static bool world_rewards(void *user) { return ((struct rig *)user)->rewards; }
static uint32_t world_hit(void *user, float x, float y)
{
    ++((struct rig *)user)->hit_calls;
    return rig_kind_at(user, x, y);
}

static bool world_pick(void *user, float x, float y, float diameter, struct touch_pick *out)
{
    struct rig *rig = user;
    (void)diameter;
    if (rig->pick_null)
        return false;
    *out = (struct touch_pick){rig_kind_at(rig, x, y), x, y};
    return true;
}

static int world_targets(void *user, float x, float y, int radius, struct touch_world_target *out,
                         int max)
{
    struct rig *rig = user;
    (void)x; (void)y; (void)radius;
    for (int index = 0; index < rig->target_count && index < max; ++index)
        out[index] = rig->targets[index];
    return rig->target_count;
}

static bool world_confirm(void *user, int x, int y, int64_t key)
{
    (void)x; (void)y; (void)key;
    return ((struct rig *)user)->confirm_result;
}

static bool rig_emit(void *user, const struct touch_event *event)
{
    struct rig *rig = user;
    if (rig->log_count < RIG_LOG)
        rig->log[rig->log_count++] = *event;
    return (event->kind != TOUCH_EVENT_SCROLL && event->kind != TOUCH_EVENT_FLING)
        || rig->scroll_accepted;
}

static void rig_init_density(struct rig *rig, float density)
{
    struct touch_config config;
    struct touch_world world = {rig, world_context, world_tool, world_size, world_epoch,
                                world_owner, world_rewards, world_hit, world_pick,
                                world_targets, world_confirm};
    memset(rig, 0, sizeof *rig);
    rig->scroll_accepted = true;
    rig->epoch = 1;
    rig->confirm_result = true;
    touch_config_default(&config, (uint32_t)RIG_W, (uint32_t)RIG_H);
    config.density = density;
    touch_recognizer_init(&rig->recognizer, &config, &world, (struct touch_event_sink){rig, rig_emit});
    input_frame_clear(&rig->frame, 0);
}

static void rig_init(struct rig *rig) { rig_init_density(rig, 1.0f); }

static void rig_region(struct rig *rig, float x0, float y0, float x1, float y1, uint32_t kind)
{
    rig->regions[rig->region_count++] = (struct rig_region){x0, y0, x1, y1, kind};
}

/* Send the current frame at time `at`. */
static void rig_step(struct rig *rig, uint64_t at)
{
    rig->now = at;
    rig->frame.timestamp_ms = at;
    CHECK_EQ(touch_recognizer_update(&rig->recognizer, &rig->frame), INPUT_FRAME_OK);
}

static void rig_set(struct rig *rig, uint32_t id, float x, float y)
{
    for (uint32_t index = 0; index < rig->frame.touch_count; ++index)
        if (rig->frame.touches[index].id == id) {
            rig->frame.touches[index].x = x;
            rig->frame.touches[index].y = y;
            return;
        }
    input_frame_add_touch(&rig->frame, id, x, y);
}

static void rig_lift(struct rig *rig, uint32_t id)
{
    uint32_t kept = 0;
    for (uint32_t index = 0; index < rig->frame.touch_count; ++index)
        if (rig->frame.touches[index].id != id)
            rig->frame.touches[kept++] = rig->frame.touches[index];
    rig->frame.touch_count = kept;
}

static void rig_clear_log(struct rig *rig) { rig->log_count = 0; }

static int rig_count(const struct rig *rig, enum touch_event_kind kind)
{
    int total = 0;
    for (int index = 0; index < rig->log_count; ++index)
        total += rig->log[index].kind == kind;
    return total;
}

static const struct touch_event rig_missing = {.kind = (enum touch_event_kind)-1};

/* The n-th (from 0) event of `kind`, or &rig_missing (all fields zero) so a failed check
 * cannot crash the probe. */
static const struct touch_event *rig_nth(const struct rig *rig, enum touch_event_kind kind, int n)
{
    for (int index = 0; index < rig->log_count; ++index)
        if (rig->log[index].kind == kind && n-- == 0)
            return &rig->log[index];
    return &rig_missing;
}

static int rig_button_events(const struct rig *rig, uint32_t button, bool down)
{
    int total = 0;
    for (int index = 0; index < rig->log_count; ++index)
        total += rig->log[index].kind == TOUCH_EVENT_MOUSE_BUTTON
            && rig->log[index].button == button && rig->log[index].down == down;
    return total;
}

static int rig_key_events(const struct rig *rig, uint32_t vk, bool down)
{
    int total = 0;
    for (int index = 0; index < rig->log_count; ++index)
        total += rig->log[index].kind == TOUCH_EVENT_KEY && rig->log[index].vk == vk
            && rig->log[index].down == down;
    return total;
}

#endif
