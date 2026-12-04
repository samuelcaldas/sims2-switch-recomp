/* target_menu: layout of WorldTargetMenu.java (constructor, lines 55-125). See target_menu.h. */
#include "target_menu.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

struct view_math {
    float scale, offset_x, offset_y, density;
};

static int dp(const struct view_math *view, float value)
{
    return (int)lroundf(value * view->density);
}

static bool config_valid(const struct target_menu_config *config, const struct target_menu_metrics *metrics)
{
    int game_width, game_height;
    if (config == NULL || metrics == NULL || metrics->text_width == NULL || metrics->line_height == NULL)
        return false;
    game_width = (int)(uint32_t)config->game_size;
    game_height = (int)(uint32_t)(config->game_size >> 32);
    if (config->width <= 0 || config->height <= 0 || game_width <= 0 || game_height <= 0)
        return false;
    if (!isfinite(config->density) || config->density <= 0.0f)
        return false;
    if (config->ground_label == NULL || config->object_label_prefix == NULL)
        return false;
    return config->safe_area.right > config->safe_area.left && config->safe_area.bottom > config->safe_area.top;
}

static bool sorts_before(const struct touch_world_target *a, const struct touch_world_target *b)
{
    bool a_ground = a->key == TARGET_MENU_GROUND_KEY, b_ground = b->key == TARGET_MENU_GROUND_KEY;
    if (a_ground != b_ground)
        return b_ground;
    if (a->anchor_y != b->anchor_y)
        return a->anchor_y < b->anchor_y;
    return a->anchor_x < b->anchor_x;
}

/* Stable insertion sort: equal targets keep input order like Java's List.sort. */
static void sort_targets(struct touch_world_target *sorted, const struct touch_world_target *targets, int count)
{
    for (int index = 0; index < count; ++index) {
        int slot = index;
        while (slot > 0 && sorts_before(&targets[index], &sorted[slot - 1])) {
            sorted[slot] = sorted[slot - 1];
            --slot;
        }
        sorted[slot] = targets[index];
    }
}

static bool name_is_blank(const struct touch_world_target *target, uint32_t length)
{
    for (uint32_t index = 0; index < length; ++index)
        if (target->name[index] > 0x20)
            return false;
    return true;
}

static void fill_label(struct target_menu_row *row, const struct target_menu_config *config, int number)
{
    const struct touch_world_target *target = &row->target;
    uint32_t length = target->name_length > sizeof target->name ? (uint32_t)sizeof target->name : target->name_length;
    if (target->key == TARGET_MENU_GROUND_KEY)
        snprintf(row->label, sizeof row->label, "%s", config->ground_label);
    else {
        memcpy(row->label, target->name, length);
        row->label[length] = '\0';
    }
    if (target->key != TARGET_MENU_GROUND_KEY && !name_is_blank(target, length)) {
        row->label_length = length;
        return;
    }
    if (target->key != TARGET_MENU_GROUND_KEY)
        snprintf(row->label, sizeof row->label, "%s%d", config->object_label_prefix, number);
    row->label_length = (uint32_t)strlen(row->label);
}

struct extent {
    float left, right, top, bottom;
};

struct measure {
    int preferred_width, row_height;
};

static void place_row(struct target_menu_row *row, const struct view_math *view, struct extent *extent)
{
    row->target_x = view->offset_x + (float)row->target.anchor_x * view->scale;
    row->target_y = view->offset_y + (float)row->target.anchor_y * view->scale;
    extent->left = fminf(extent->left, row->target_x);
    extent->right = fmaxf(extent->right, row->target_x);
    extent->top = fminf(extent->top, row->target_y);
    extent->bottom = fmaxf(extent->bottom, row->target_y);
}

static void measure_row(const struct target_menu_row *row, const struct view_math *view,
                        const struct target_menu_metrics *metrics, struct measure *measure)
{
    float width = metrics->text_width(metrics->user, row->label, row->label_length);
    int line = (int)ceilf(metrics->line_height(metrics->user));
    measure->preferred_width = (int)fmaxf((float)measure->preferred_width,
                                          ceilf(width) + (float)dp(view, TARGET_MENU_TEXT_PADDING_DP));
    if (line * 2 + dp(view, TARGET_MENU_ROW_PADDING_DP) > measure->row_height)
        measure->row_height = line * 2 + dp(view, TARGET_MENU_ROW_PADDING_DP);
}

static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }

static void place_list(struct target_menu *menu, const struct target_menu_config *config,
                       const struct view_math *view, const struct extent *extent, int preferred_width)
{
    int left = config->safe_area.left + dp(view, TARGET_MENU_SIDE_MARGIN_DP);
    int right = config->safe_area.right - dp(view, TARGET_MENU_SIDE_MARGIN_DP);
    int top = config->safe_area.top + dp(view, TARGET_MENU_VERTICAL_MARGIN_DP);
    int bottom = config->safe_area.bottom - dp(view, TARGET_MENU_VERTICAL_MARGIN_DP);
    int left_space = (int)extent->left - left, right_space = right - (int)ceilf(extent->right);
    int space, gap, x, y, max_width = dp(view, TARGET_MENU_MAX_WIDTH_DP), min_width = dp(view, TARGET_MENU_MIN_WIDTH_DP);
    menu->on_right = right_space >= left_space;
    space = menu->on_right ? right_space : left_space;
    menu->list_width = imax(1, imin(imin(max_width, preferred_width), imin(right - left, imax(min_width, space - dp(view, TARGET_MENU_GAP_DP)))));
    gap = imin(dp(view, TARGET_MENU_GAP_DP), imax(0, space - menu->list_width));
    menu->content_height = menu->row_height * menu->count;
    menu->list_height = imax(1, imin(bottom - top, menu->content_height));
    x = menu->on_right ? (int)ceilf(extent->right) + gap : (int)extent->left - gap - menu->list_width;
    y = (int)lroundf((extent->top + extent->bottom) * 0.5f - (float)menu->list_height * 0.5f);
    menu->left = imax(left, imin(right - menu->list_width, x));
    menu->top = imax(top, imin(bottom - menu->list_height, y));
    menu->scrollbar_visible = menu->content_height > menu->list_height;
}

enum target_menu_status target_menu_build(struct target_menu *menu, const struct target_menu_config *config,
                                          const struct target_menu_metrics *metrics,
                                          const struct touch_world_target *targets, int count)
{
    struct target_menu built;
    struct touch_world_target sorted[TARGET_MENU_MAX_ROWS];
    struct view_math view;
    struct extent extent;
    struct measure measure;
    float game_width, game_height;
    if (menu == NULL || targets == NULL || !config_valid(config, metrics))
        return TARGET_MENU_BAD_GEOMETRY;
    if (count <= 0)
        return TARGET_MENU_EMPTY;
    if (count > TARGET_MENU_MAX_ROWS)
        return TARGET_MENU_TOO_MANY;
    game_width = (float)(int)(uint32_t)config->game_size;
    game_height = (float)(int)(uint32_t)(config->game_size >> 32);
    view.density = config->density;
    view.scale = fminf((float)config->width / game_width, (float)config->height / game_height);
    view.offset_x = ((float)config->width - game_width * view.scale) * 0.5f;
    view.offset_y = ((float)config->height - game_height * view.scale) * 0.5f;
    extent = (struct extent){(float)config->width, 0.0f, (float)config->height, 0.0f};
    measure = (struct measure){dp(&view, TARGET_MENU_MIN_WIDTH_DP), dp(&view, TARGET_MENU_MIN_ROW_DP)};
    memset(&built, 0, sizeof built);
    sort_targets(sorted, targets, count);
    built.count = count;
    built.focus = -1;
    for (int index = 0; index < count; ++index) {
        built.rows[index].target = sorted[index];
        fill_label(&built.rows[index], config, index + 1);
        place_row(&built.rows[index], &view, &extent);
        measure_row(&built.rows[index], &view, metrics, &measure);
    }
    built.row_height = measure.row_height;
    place_list(&built, config, &view, &extent, measure.preferred_width);
    *menu = built;
    return TARGET_MENU_OK;
}
