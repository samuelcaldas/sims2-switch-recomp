/* touch_recognizer: public API, frame ingestion, game-state helpers, back and controller input.
 * Port of TouchLayer.java; see touch_recognizer.h and docs/sot/switch-java-port-map.md. */
#include <string.h>

#include "touch_internal.h"

void touch_config_default(struct touch_config *config, uint32_t width, uint32_t height)
{
    *config = (struct touch_config){width, height, TOUCH_DENSITY_HANDHELD, true,
                                    TOUCH_DEFAULT_TARGET_RADIUS};
}

void touch_recognizer_init(struct touch_recognizer *recognizer, const struct touch_config *config,
                           const struct touch_world *world, struct touch_event_sink sink)
{
    memset(recognizer, 0, sizeof *recognizer);
    recognizer->config = *config;
    recognizer->world = *world;
    recognizer->sink = sink;
    recognizer->pointer = TOUCH_NO_POINTER;
    recognizer->second = TOUCH_NO_POINTER;
}

static void sync_context(struct touch_recognizer *recognizer, uint32_t value)
{
    struct touch_flags *flag = &recognizer->flag;
    uint32_t text = TOUCH_CONTEXT_TEXT_FOCUS, old = recognizer->context;
    if (old != value && flag->flinging)
        touch_stop_fling(recognizer);
    if ((value & TOUCH_CONTEXT_OPTIONS) != 0 && (old & TOUCH_CONTEXT_OPTIONS) == 0
        && (old & TOUCH_CONTEXT_WORLD_MODES) != 0)
        recognizer->option_return_context = old & TOUCH_CONTEXT_WORLD_MODES;
    touch_controller_sync(recognizer, value);
    if (flag->camera_contact
        && (value & (TOUCH_CONTEXT_BLOCKERS | text | TOUCH_CONTEXT_CAS)) != 0)
        touch_release_all(recognizer);
    if ((old & ~text) != (value & ~text)
        && (flag->held || recognizer->pending.active || flag->camera || flag->ui_pan
            || flag->single_camera || flag->camera_contact))
        touch_release_all(recognizer);
    recognizer->context = value;
}

static void ingest_moves(struct touch_recognizer *recognizer, const struct input_frame *frame)
{
    bool moved = false;
    for (uint32_t index = 0; index < frame->touch_count; ++index) {
        struct touch_contact *contact = touch_find_contact(recognizer, frame->touches[index].id);
        if (contact == NULL || (contact->x == frame->touches[index].x && contact->y == frame->touches[index].y))
            continue;
        contact->x = frame->touches[index].x;
        contact->y = frame->touches[index].y;
        moved = true;
    }
    if (moved)
        touch_on_move(recognizer);
}

static void ingest_downs(struct touch_recognizer *recognizer, const struct input_frame *frame)
{
    for (uint32_t index = 0; index < frame->touch_count; ++index) {
        const struct touch_point *point = &frame->touches[index];
        bool first = recognizer->contact_count == 0;
        if (touch_find_contact(recognizer, point->id) != NULL)
            continue;
        recognizer->contacts[recognizer->contact_count++] = (struct touch_contact){true, point->id, point->x, point->y};
        if (recognizer->flag.blocked)
            continue;
        if (first)
            touch_on_down(recognizer, point->id);
        else
            touch_on_pointer_down(recognizer, point->id);
    }
}

static bool in_frame(const struct input_frame *frame, uint32_t id)
{
    for (uint32_t index = 0; index < frame->touch_count; ++index)
        if (frame->touches[index].id == id)
            return true;
    return false;
}

static void ingest_ups(struct touch_recognizer *recognizer, const struct input_frame *frame)
{
    for (uint32_t index = 0; index < recognizer->contact_count;) {
        uint32_t id = recognizer->contacts[index].id;
        if (in_frame(frame, id)) {
            ++index;
            continue;
        }
        if (!recognizer->flag.blocked)
            touch_on_up(recognizer, id, recognizer->contact_count == 1);
        memmove(&recognizer->contacts[index], &recognizer->contacts[index + 1],
                (recognizer->contact_count - index - 1) * sizeof recognizer->contacts[0]);
        --recognizer->contact_count;
    }
}

void touch_recognizer_tick(struct touch_recognizer *recognizer, uint64_t now_ms)
{
    if (now_ms < recognizer->now_ms)
        now_ms = recognizer->now_ms;
    touch_run_timers(recognizer, now_ms);
    sync_context(recognizer, recognizer->world.context(recognizer->world.user));
    touch_sync_tool_token(recognizer, recognizer->world.tool_token(recognizer->world.user));
}

enum input_frame_status touch_recognizer_update(struct touch_recognizer *recognizer,
                                                const struct input_frame *frame)
{
    enum input_frame_status status = input_frame_validate(frame);
    if (status != INPUT_FRAME_OK)
        return status;
    touch_recognizer_tick(recognizer, frame->timestamp_ms);
    ingest_moves(recognizer, frame);
    ingest_downs(recognizer, frame);
    ingest_ups(recognizer, frame);
    return INPUT_FRAME_OK;
}

void touch_recognizer_set_blocked(struct touch_recognizer *recognizer, bool blocked)
{
    if (blocked)
        touch_release_all(recognizer);
    recognizer->flag.blocked = blocked;
}

void touch_recognizer_release(struct touch_recognizer *recognizer)
{
    touch_release_all(recognizer);
}
