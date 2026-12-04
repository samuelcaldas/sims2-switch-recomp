/* touch_recognizer: reads of game state and gesture origin (TouchLayer stableOrigin, validate,
 * navigation, syncToolToken). */
#include "touch_internal.h"

float touch_threshold(const struct touch_recognizer *recognizer)
{
    return TOUCH_SLOP_DP * recognizer->config.density;
}

uint32_t touch_hit(struct touch_recognizer *recognizer, float x, float y)
{
    return recognizer->world.hit_kind(recognizer->world.user, x / (float)recognizer->config.width,
                                      y / (float)recognizer->config.height);
}

bool touch_stable_origin(struct touch_recognizer *recognizer)
{
    struct touch_world *world = &recognizer->world;
    return !recognizer->flag.blocked && recognizer->config.width == recognizer->origin_width
        && recognizer->config.height == recognizer->origin_height
        && world->context(world->user) == recognizer->origin_context
        && world->tool_token(world->user) == recognizer->origin_token
        && world->game_size(world->user) == recognizer->origin_size
        && world->layout_epoch(world->user) == recognizer->origin_epoch;
}

bool touch_town_lot_gesture(const struct touch_recognizer *recognizer)
{
    return recognizer->origin_context == TOUCH_CONTEXT_TOWN
        && (int)recognizer->origin_token == TOUCH_TOOL_TOWN_LOT;
}

bool touch_navigation(const struct touch_recognizer *recognizer)
{
    uint32_t context = recognizer->origin_context;
    return ((context & (TOUCH_CONTEXT_TOWN | TOUCH_CONTEXT_CAS)) != 0 && !touch_town_lot_gesture(recognizer))
        || recognizer->tool == TOUCH_TOOL_HAND
        || ((context & TOUCH_CONTEXT_LIVE) != 0 && recognizer->tool == 0);
}

bool touch_camera_allowed(const struct touch_recognizer *recognizer)
{
    uint32_t context = recognizer->origin_context;
    return touch_navigation(recognizer) || touch_town_lot_gesture(recognizer)
        || ((context & (TOUCH_CONTEXT_BUY | TOUCH_CONTEXT_BUILD)) != 0 && recognizer->tool >= 2
            && recognizer->origin_token != 0);
}

bool touch_validate(struct touch_recognizer *recognizer, float x, float y, uint64_t expected,
                    uint32_t mode)
{
    struct touch_world *world = &recognizer->world;
    uint32_t hit = touch_hit(recognizer, x, y), context = world->context(world->user);
    uint32_t text = TOUCH_CONTEXT_TEXT_FOCUS;
    return !recognizer->flag.blocked && (hit & TOUCH_KIND_CLASS_MASK) == TOUCH_KIND_WORLD
        && (context & ~text) == (mode & ~text) && (context & TOUCH_CONTEXT_BLOCKERS) == 0
        && world->tool_token(world->user) == expected
        && ((context & text) == 0 || (context & TOUCH_CONTEXT_CAS) != 0);
}

struct touch_contact *touch_find_contact(struct touch_recognizer *recognizer, int64_t id)
{
    for (uint32_t index = 0; index < recognizer->contact_count; ++index)
        if ((int64_t)recognizer->contacts[index].id == id)
            return &recognizer->contacts[index];
    return NULL;
}

static bool click_blocks_tool_change(const struct touch_recognizer *recognizer)
{
    const struct touch_click *click = &recognizer->pending;
    return click->active && (click->kind & TOUCH_KIND_CLASS_MASK) == TOUCH_KIND_WORLD
        && (!click->down || touch_click_captures_world(click));
}

/* TouchLayer.syncToolToken (without the Hand pickup anchor and the object preview). */
void touch_sync_tool_token(struct touch_recognizer *recognizer, uint64_t value)
{
    struct touch_flags *flag = &recognizer->flag;
    bool world_origin = (recognizer->origin_kind & TOUCH_KIND_CLASS_MASK) == TOUCH_KIND_WORLD;
    if (recognizer->token != value
        && ((flag->held && world_origin) || click_blocks_tool_change(recognizer)
            || (flag->camera_contact && recognizer->pointer != TOUCH_NO_POINTER)))
        touch_release_all(recognizer);
    recognizer->token = value;
    recognizer->tool = (int)value;
}

/* TouchLayer.syncContext. */