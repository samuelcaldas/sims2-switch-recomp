/* target_menu input side: hit test, scrolling, pad focus, selection, lead lines. See target_menu.h. */
#include "target_menu.h"

#include <math.h>
#include <stddef.h>

static bool inside_list(const struct target_menu *menu, float x, float y)
{
    if (!isfinite(x) || !isfinite(y))
        return false;
    return x >= (float)menu->left && x < (float)(menu->left + menu->list_width)
        && y >= (float)menu->top && y < (float)(menu->top + menu->list_height);
}

enum target_menu_hit_kind target_menu_hit_test(const struct target_menu *menu, float x, float y, int *row)
{
    int index;
    *row = -1;
    if (!inside_list(menu, x, y))
        return TARGET_MENU_HIT_BACKGROUND;
    index = ((int)y - menu->top + menu->scroll_y) / menu->row_height;
    if (index < 0 || index >= menu->count)
        return TARGET_MENU_HIT_BACKGROUND;
    *row = index;
    return TARGET_MENU_HIT_ROW;
}

static int clamp_scroll(const struct target_menu *menu, int value)
{
    int maximum = menu->content_height - menu->list_height;
    if (maximum < 0)
        maximum = 0;
    return value < 0 ? 0 : (value > maximum ? maximum : value);
}

int target_menu_scroll(struct target_menu *menu, int delta)
{
    menu->scroll_y = clamp_scroll(menu, menu->scroll_y + delta);
    return menu->scroll_y;
}

static void scroll_into_view(struct target_menu *menu, int row)
{
    int row_top = row * menu->row_height, row_bottom = row_top + menu->row_height;
    if (row_top < menu->scroll_y)
        menu->scroll_y = row_top;
    if (row_bottom > menu->scroll_y + menu->list_height)
        menu->scroll_y = row_bottom - menu->list_height;
    menu->scroll_y = clamp_scroll(menu, menu->scroll_y);
}

void target_menu_move_focus(struct target_menu *menu, int delta)
{
    int step = delta < 0 ? -1 : (delta > 0 ? 1 : 0);
    int next = menu->focus < 0 ? (step < 0 ? menu->count - 1 : 0) : menu->focus + step;
    if (menu->count <= 0)
        return;
    menu->focus = next < 0 ? 0 : (next >= menu->count ? menu->count - 1 : next);
    scroll_into_view(menu, menu->focus);
}

struct target_menu_selection target_menu_select(const struct target_menu *menu, int row, bool world_current)
{
    if (row < 0 || row >= menu->count)
        return (struct target_menu_selection){TARGET_MENU_ACTION_NONE, NULL};
    if (!world_current)
        return (struct target_menu_selection){TARGET_MENU_ACTION_CLOSE, NULL};
    return (struct target_menu_selection){TARGET_MENU_ACTION_SELECT, &menu->rows[row].target};
}

struct target_menu_selection target_menu_pad(struct target_menu *menu, enum target_menu_pad event)
{
    bool was_pressed = menu->confirm_pressed;
    if (event == TARGET_MENU_PAD_CANCEL_UP)
        return (struct target_menu_selection){TARGET_MENU_ACTION_CLOSE, NULL};
    if (event == TARGET_MENU_PAD_CONFIRM_DOWN) {
        menu->confirm_pressed = true;
        return (struct target_menu_selection){TARGET_MENU_ACTION_NONE, NULL};
    }
    menu->confirm_pressed = false;
    if (!was_pressed)
        return (struct target_menu_selection){TARGET_MENU_ACTION_NONE, NULL};
    return target_menu_select(menu, menu->focus, true);
}

struct target_menu_lead target_menu_lead_line(const struct target_menu *menu, int row)
{
    struct target_menu_lead lead = {0};
    float centre, edge;
    if (row < 0 || row >= menu->count)
        return lead;
    centre = (float)(menu->top + row * menu->row_height - menu->scroll_y) + (float)menu->row_height * 0.5f;
    if (!(centre > (float)menu->top && centre < (float)(menu->top + menu->list_height)))
        return lead;
    edge = (float)(menu->on_right ? menu->left : menu->left + menu->list_width);
    lead.visible = true;
    lead.x[0] = edge;
    lead.y[0] = centre;
    lead.x[2] = menu->rows[row].target_x;
    lead.y[2] = menu->rows[row].target_y;
    lead.x[1] = edge + (lead.x[2] - edge) * 0.25f;
    lead.y[1] = centre + (lead.y[2] - centre) * 0.25f;
    return lead;
}
