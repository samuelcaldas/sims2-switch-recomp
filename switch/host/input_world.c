#include "input_world.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "input.h"
#include "sims2_settings.h"
#include "view_fit.h"

static struct view_fit current_fit(struct input_world_context *context)
{
    int width, height;
    const struct mode_profile *profile = &context->config->profiles[context->mode];
    void_input_screen_size(&width, &height);
    return (struct view_fit){width, height, profile->render_width, profile->render_height};
}

static bool game_point(struct input_world_context *context, float x, float y, int *gx, int *gy)
{
    struct view_fit fit = current_fit(context);
    return view_fit_to_game(&fit, x, y, gx, gy);
}

static uint32_t world_context(void *user)
{
    (void)user;
    return s2_touch_context();
}

static uint64_t world_tool(void *user)
{
    (void)user;
    return s2_touch_tool_token();
}

static uint64_t world_size(void *user)
{
    int width, height;
    (void)user;
    void_input_screen_size(&width, &height);
    return width > 0 && height > 0 ? (uint64_t)(uint32_t)height << 32 | (uint32_t)width : 0;
}

static uint64_t world_epoch(void *user)
{
    (void)user;
    return s2_touch_layout_epoch();
}

static uint64_t world_scroll_owner(void *user)
{
    (void)user;
    return s2_touch_scroll_owner();
}

static bool world_rewards(void *user)
{
    (void)user;
    return s2_touch_rewards() != 0;
}

static uint32_t world_hit_kind(void *user, float x, float y)
{
    int gx, gy;
    if (s2_touch_context() & S2_TOUCH_LOADING)
        return 1;
    return game_point(user, x, y, &gx, &gy) ? (uint32_t)s2_touch_pick(gx, gy) : 1;
}

static bool world_ui_pick(void *user, float x, float y, float diameter, struct touch_pick *out)
{
    struct input_world_context *context = user;
    struct view_fit fit = current_fit(context);
    int gx, gy, edge_x, edge_y, kind;
    uint64_t point;
    if (!isfinite(diameter) || diameter <= 0 || diameter > .25f || !game_point(context, x, y, &gx, &gy))
        return false;
    float edge = x < .5f ? x + diameter : x - diameter;
    if (!game_point(context, edge, y, &edge_x, &edge_y))
        return false;
    point = (uint64_t)(uint32_t)gy << 32 | (uint32_t)gx;
    kind = (s2_touch_context() & S2_TOUCH_LOADING) ? 1 : s2_touch_ui_pick(gx, gy, abs(edge_x - gx), &point);
    out->kind = (uint32_t)kind;
    out->x = (float)(uint32_t)point / fit.game_width;
    out->y = (float)(uint32_t)(point >> 32) / fit.game_height;
    return kind != 0;
}

static int world_targets(void *user, float x, float y, int radius, struct touch_world_target *out, int max)
{
    static s2_world_targets targets;
    int gx, gy, count;
    if (max <= 0 || !game_point(user, x, y, &gx, &gy))
        return 0;
    count = s2_touch_world_targets(gx, gy, radius, &targets) ? (int)targets.count : 0;
    for (int index = 0; index < count && index < max; ++index) {
        s2_world_target *source = &targets.items[index];
        struct touch_world_target *target = &out[index];
        size_t length = strnlen(source->name, sizeof source->name);
        *target = (struct touch_world_target){source->x, source->y, source->anchor_x, source->anchor_y,
                                               (int64_t)source->key, {0}, 0};
        target->name_length = length < sizeof target->name ? length : sizeof target->name;
        memcpy(target->name, source->name, target->name_length);
    }
    return count < max ? count : max;
}

static bool world_confirm_target(void *user, int x, int y, int64_t key)
{
    int width, height;
    (void)user;
    void_input_screen_size(&width, &height);
    return x >= 0 && x < width && y >= 0 && y < height && s2_touch_world_confirm(x, y, (uint64_t)key);
}

struct touch_world input_world_runtime(struct input_world_context *context)
{
    return (struct touch_world){context, world_context, world_tool, world_size, world_epoch, world_scroll_owner,
                                world_rewards, world_hit_kind, world_ui_pick, world_targets, world_confirm_target};
}
