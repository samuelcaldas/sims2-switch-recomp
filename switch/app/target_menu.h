/* target_menu: layout and hit-test model of android/app/src/org/sims2/port/WorldTargetMenu.java.
 *
 * Purpose: when a Live-mode tap finds several targets, the menu lists them beside the scene with
 * lead lines to each target. This module only computes geometry and answers input questions; it
 * never draws (drawing goes through the game's GLES overlay later) and never reads libnx.
 *
 * Inputs: view size, safe area, game size, density (dp to px), the targets from touch_world, text
 * metrics injected through target_menu_metrics (the Java measured with an Android Paint).
 * Layout rules ported from the Java: rows sorted ground last, then anchor y, then anchor x (stable);
 * the list sits on the side with more room (right on ties), 134..270 dp wide, 12/8 dp from the safe
 * area, vertically centred on the targets and clamped; it scrolls when taller than the safe area.
 * Failure: target_menu_status values; the menu is left unchanged on error.
 * Limits: 1..TOUCH_MAX_TARGETS rows (the recogniser opens it for 2 or more); labels up to 63 bytes.
 */
#ifndef SWITCH_APP_TARGET_MENU_H
#define SWITCH_APP_TARGET_MENU_H

#include <stdbool.h>
#include <stdint.h>

#include "touch_world.h"

#define TARGET_MENU_MAX_ROWS 16
#define TARGET_MENU_LABEL_BYTES 64
/* dp values of WorldTargetMenu.java */
#define TARGET_MENU_MIN_WIDTH_DP 134.0f
#define TARGET_MENU_MAX_WIDTH_DP 270.0f
#define TARGET_MENU_MIN_ROW_DP 48.0f
#define TARGET_MENU_ROW_PADDING_DP 10.0f
#define TARGET_MENU_TEXT_PADDING_DP 30.0f
#define TARGET_MENU_SIDE_MARGIN_DP 12.0f
#define TARGET_MENU_VERTICAL_MARGIN_DP 8.0f
#define TARGET_MENU_GAP_DP 52.0f
#define TARGET_MENU_GROUND_KEY (-1)

enum target_menu_status {
    TARGET_MENU_OK = 0,
    TARGET_MENU_EMPTY,        /* no targets */
    TARGET_MENU_TOO_MANY,     /* more than TARGET_MENU_MAX_ROWS */
    TARGET_MENU_BAD_GEOMETRY, /* zero or negative size, non-finite density, empty safe area */
    TARGET_MENU_BAD_INDEX     /* row index out of range */
};

enum target_menu_hit_kind { TARGET_MENU_HIT_BACKGROUND, TARGET_MENU_HIT_ROW };

enum target_menu_action { TARGET_MENU_ACTION_NONE, TARGET_MENU_ACTION_CLOSE, TARGET_MENU_ACTION_SELECT };

enum target_menu_pad { TARGET_MENU_PAD_CONFIRM_DOWN, TARGET_MENU_PAD_CONFIRM_UP, TARGET_MENU_PAD_CANCEL_UP };

struct target_menu_rect {
    int left, top, right, bottom;
};

struct target_menu_metrics {
    void *user;
    float (*text_width)(void *user, const char *utf8, uint32_t length);
    float (*line_height)(void *user);
};

struct target_menu_config {
    int width, height;
    struct target_menu_rect safe_area;
    uint64_t game_size; /* width low 32 bits, height high */
    float density;
    const char *ground_label;        /* e.g. "Ground" */
    const char *object_label_prefix; /* e.g. "Object ", followed by the 1-based row number */
};

struct target_menu_row {
    char label[TARGET_MENU_LABEL_BYTES];
    uint32_t label_length;
    float target_x, target_y; /* anchor in view pixels */
    struct touch_world_target target;
};

struct target_menu {
    struct target_menu_row rows[TARGET_MENU_MAX_ROWS];
    int count, left, top, list_width, list_height, row_height, content_height, scroll_y, focus;
    bool on_right, scrollbar_visible, confirm_pressed;
};

struct target_menu_selection {
    enum target_menu_action action;
    const struct touch_world_target *target; /* set for SELECT */
};

struct target_menu_lead {
    bool visible;
    float x[3], y[3]; /* polyline: list edge, quarter way, target */
};

/* Build the layout. On error `menu` is untouched. */
enum target_menu_status target_menu_build(struct target_menu *menu, const struct target_menu_config *config,
                                          const struct target_menu_metrics *metrics,
                                          const struct touch_world_target *targets, int count);

/* What is at view point (x, y)? Sets *row for ROW hits. Outside the list is BACKGROUND (a tap
 * there closes the menu in the Java). */
enum target_menu_hit_kind target_menu_hit_test(const struct target_menu *menu, float x, float y, int *row);

/* Scroll by `delta` pixels, clamped to the content; returns the new offset. */
int target_menu_scroll(struct target_menu *menu, int delta);

/* Move the pad focus by -1 or +1 (clamped, no wrap), scrolling it into view. The first move
 * focuses the first (or last, for -1) row. */
void target_menu_move_focus(struct target_menu *menu, int delta);

/* Pad input (WorldTargetMenu.handlePadKey): confirm needs a down then an up on a focused row;
 * cancel on key up closes. */
struct target_menu_selection target_menu_pad(struct target_menu *menu, enum target_menu_pad event);

/* A row was tapped or confirmed. `world_current` is the Java isCurrent(): when false the menu
 * closes without choosing. Out-of-range rows give NONE. */
struct target_menu_selection target_menu_select(const struct target_menu *menu, int row, bool world_current);

/* Lead line of one row; not visible when the row scrolled out of the list (strict edges). */
struct target_menu_lead target_menu_lead_line(const struct target_menu *menu, int row);

#endif
