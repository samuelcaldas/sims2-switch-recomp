/* Host check for target_menu (WorldTargetMenu.java layout and hit-test model).
 * Metrics are fake: 8 px per byte, line height 20 px. Expected numbers are worked out by hand
 * from the Java formulas, see the arithmetic in each comment. */
#include <math.h>
#include <string.h>

#include "check_support.h"
#include "target_menu.h"

static float fake_width(void *user, const char *utf8, uint32_t length)
{
    (void)user; (void)utf8;
    return 8.0f * (float)length;
}

static float fake_line(void *user)
{
    (void)user;
    return 20.0f;
}

static const struct target_menu_metrics METRICS = {NULL, fake_width, fake_line};

static struct target_menu_config config(float density)
{
    return (struct target_menu_config){1280, 720, {0, 0, 1280, 720}, (uint64_t)720 << 32 | 1280u, density,
                                       "Ground", "Object "};
}

static struct touch_world_target target(int x, int y, int64_t key, const char *name)
{
    struct touch_world_target result = {x, y, x, y, key, {0}, 0};
    result.name_length = (uint32_t)strlen(name);
    memcpy(result.name, name, result.name_length);
    return result;
}

static void check_sort_order_and_labels(void) /* rows W1..W6 */
{
    struct target_menu menu;
    struct touch_world_target targets[5] = {
        target(500, 300, TARGET_MENU_GROUND_KEY, ""), target(400, 200, 7, "Table"),
        target(300, 200, 8, "Chair"), target(300, 200, 9, "  \t"), target(600, 100, 10, "Lamp")};
    struct target_menu_config cfg = config(1.0f);
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, targets, 5), TARGET_MENU_OK);
    CHECK_EQ(menu.rows[0].target.key, 10);          /* y 100 first */
    CHECK_EQ(menu.rows[1].target.key, 8);           /* y 200, x 300, input order kept on the tie */
    CHECK_EQ(menu.rows[2].target.key, 9);           /* y 200, x 300 (second of the tie) */
    CHECK_EQ(menu.rows[3].target.key, 7);           /* y 200, x 400 */
    CHECK_EQ(menu.rows[4].target.key, TARGET_MENU_GROUND_KEY); /* ground always last */
    CHECK(strcmp(menu.rows[4].label, "Ground") == 0);
    CHECK(strcmp(menu.rows[2].label, "Object 3") == 0);        /* blank name: sorted index + 1 */
    CHECK(strcmp(menu.rows[0].label, "Lamp") == 0);
}

static void check_trim_boundary(void) /* row W7 */
{
    struct target_menu menu;
    struct touch_world_target targets[2] = {target(100, 100, 1, "\x20\x21"), target(200, 200, 2, "\x1f \x20")};
    struct target_menu_config cfg = config(1.0f);
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, targets, 2), TARGET_MENU_OK);
    CHECK_EQ(menu.rows[0].label_length, 2);           /* 0x21 is not trimmed away: the name is used */
    CHECK(strcmp(menu.rows[1].label, "Object 2") == 0); /* only characters <= 0x20 */
}

static void check_right_side_layout(void) /* rows W8..W12, numbers from the header comment */
{
    struct target_menu menu;
    struct touch_world_target targets[2] = {target(300, 300, 1, "Chair"), target(320, 400, 2, "Table")};
    struct target_menu_config cfg = config(1.0f);
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, targets, 2), TARGET_MENU_OK);
    CHECK(menu.on_right);
    CHECK_EQ(menu.list_width, 134);   /* labels 40 + 30 px are below the 134 dp floor */
    CHECK_EQ(menu.left, 372);         /* ceil(320) + gap 52 */
    CHECK_EQ(menu.row_height, 50);    /* max(48, 2 * 20 + 10) */
    CHECK_EQ(menu.list_height, 100);
    CHECK_EQ(menu.top, 300);          /* round(350 - 50) */
    CHECK(!menu.scrollbar_visible);
}

static void check_left_side_and_ties(void) /* rows W13 W14 */
{
    struct target_menu menu;
    struct touch_world_target targets[2] = {target(1000, 300, 1, "A"), target(1040, 400, 2, "B")};
    struct target_menu_config cfg = config(1.0f);
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, targets, 2), TARGET_MENU_OK);
    CHECK(!menu.on_right);
    CHECK_EQ(menu.left, 1000 - 52 - 134);
    /* equal room on both sides goes right: leftmost 400 -> space 388; rightmost 880 -> 1268-880 = 388 */
    struct touch_world_target tie[2] = {target(400, 300, 1, "A"), target(880, 400, 2, "B")};
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, tie, 2), TARGET_MENU_OK);
    CHECK(menu.on_right);
}

static void check_width_limits_and_clamping(void) /* rows W15 W16 W17 */
{
    struct target_menu menu;
    struct touch_world_target longer[2] = {target(100, 300, 1, "0123456789012345678901234567890123456789"),
                                            target(120, 400, 2, "x")};
    struct target_menu_config cfg = config(1.0f);
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, longer, 2), TARGET_MENU_OK);
    CHECK_EQ(menu.list_width, 270);   /* 40 * 8 + 30 = 350, capped at 270 dp */
    struct touch_world_target edge[2] = {target(40, 300, 1, "A"), target(1230, 400, 2, "B")};
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, edge, 2), TARGET_MENU_OK);
    CHECK(menu.on_right);             /* left space 28, right space 38 */
    CHECK_EQ(menu.list_width, 134);
    CHECK_EQ(menu.left, 1134);        /* x would be 1230, clamped to right - listWidth */
}

static void check_density_rounding(void) /* row W18 */
{
    struct target_menu menu;
    struct touch_world_target targets[2] = {target(300, 300, 1, "A"), target(320, 400, 2, "B")};
    struct target_menu_config cfg = config(1.5f);
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, targets, 2), TARGET_MENU_OK);
    CHECK_EQ(menu.list_width, 201);   /* round(134 * 1.5) */
    CHECK_EQ(menu.row_height, 72);    /* max(round(48 * 1.5) = 72, 2 * 20 + round(15) = 55) */
    CHECK_EQ(menu.left, 320 + 78);    /* gap round(52 * 1.5) = 78 */
}

static void check_letterbox_scale(void) /* row W19 */
{
    struct target_menu menu;
    struct touch_world_target targets[2] = {target(400, 300, 1, "A"), target(400, 300, 2, "B")};
    struct target_menu_config cfg = config(1.0f);
    cfg.width = 1000;
    cfg.height = 500;
    cfg.safe_area = (struct target_menu_rect){0, 0, 1000, 500};
    cfg.game_size = (uint64_t)600 << 32 | 800u; /* scale min(1.25, 0.8333) = 0.8333; offset x 166.67 */
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, targets, 2), TARGET_MENU_OK);
    CHECK_NEAR(menu.rows[0].target_x, 166.6667 + 400 * 0.833333, 1e-2);
    CHECK_NEAR(menu.rows[0].target_y, 300 * 0.833333, 1e-2);
}

static void check_tall_list_scrolls(void) /* rows W20 W21 W22 */
{
    struct target_menu menu;
    struct touch_world_target targets[16];
    struct target_menu_config cfg = config(1.0f);
    for (int index = 0; index < 16; ++index)
        targets[index] = target(300, 40 * index + 50, index + 1, "Obj");
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, targets, 16), TARGET_MENU_OK);
    CHECK_EQ(menu.content_height, 800);
    CHECK_EQ(menu.list_height, 704);  /* safe height 720 - 8 - 8 */
    CHECK_EQ(menu.top, 8);
    CHECK(menu.scrollbar_visible);
    CHECK_EQ(target_menu_scroll(&menu, 50), 50);
    CHECK_EQ(target_menu_scroll(&menu, 500), 96); /* 800 - 704 */
    CHECK_EQ(target_menu_scroll(&menu, -500), 0);
}

static void check_hit_testing(void) /* rows W23..W27 */
{
    struct target_menu menu;
    struct touch_world_target targets[2] = {target(300, 300, 1, "Chair"), target(320, 400, 2, "Table")};
    struct target_menu_config cfg = config(1.0f);
    int row = -1;
    target_menu_build(&menu, &cfg, &METRICS, targets, 2);   /* list x 372..506, y 300..400, rows 50 high */
    CHECK_EQ(target_menu_hit_test(&menu, 372, 300, &row), TARGET_MENU_HIT_ROW);
    CHECK_EQ(row, 0);
    CHECK_EQ(target_menu_hit_test(&menu, 400, 349.9f, &row), TARGET_MENU_HIT_ROW);
    CHECK_EQ(row, 0);
    CHECK_EQ(target_menu_hit_test(&menu, 400, 350, &row), TARGET_MENU_HIT_ROW);
    CHECK_EQ(row, 1);
    CHECK_EQ(target_menu_hit_test(&menu, 505.9f, 399.9f, &row), TARGET_MENU_HIT_ROW);
    CHECK_EQ(target_menu_hit_test(&menu, 506, 350, &row), TARGET_MENU_HIT_BACKGROUND); /* right edge exclusive */
    CHECK_EQ(target_menu_hit_test(&menu, 400, 400, &row), TARGET_MENU_HIT_BACKGROUND); /* bottom exclusive */
    CHECK_EQ(target_menu_hit_test(&menu, 371.9f, 350, &row), TARGET_MENU_HIT_BACKGROUND);
    CHECK_EQ(target_menu_hit_test(&menu, NAN, 350, &row), TARGET_MENU_HIT_BACKGROUND);
}

static void check_hit_test_follows_scroll(void) /* row W28 */
{
    struct target_menu menu;
    struct touch_world_target targets[16];
    struct target_menu_config cfg = config(1.0f);
    int row = -1;
    for (int index = 0; index < 16; ++index)
        targets[index] = target(300, 40 * index + 50, index + 1, "Obj");
    target_menu_build(&menu, &cfg, &METRICS, targets, 16);
    target_menu_scroll(&menu, 60);
    CHECK_EQ(target_menu_hit_test(&menu, menu.left + 5.0f, 8.0f, &row), TARGET_MENU_HIT_ROW);
    CHECK_EQ(row, 1);                 /* y 8 + scroll 60 = 68 -> row 1 (50..99) */
}

static void check_lead_lines(void) /* rows W29 W30 */
{
    struct target_menu menu;
    struct touch_world_target targets[16];
    struct target_menu_config cfg = config(1.0f);
    for (int index = 0; index < 16; ++index)
        targets[index] = target(300, 40 * index + 50, index + 1, "Obj");
    target_menu_build(&menu, &cfg, &METRICS, targets, 16);
    struct target_menu_lead lead = target_menu_lead_line(&menu, 0);
    CHECK(lead.visible);
    CHECK_NEAR(lead.y[0], 8 + 25, 1e-6);          /* row centre */
    CHECK_NEAR(lead.x[0], menu.left, 1e-6);       /* list edge facing the targets (left edge on the right side) */
    CHECK_NEAR(lead.x[1], menu.left + (300 - menu.left) * 0.25, 1e-3);
    CHECK_NEAR(lead.x[2], 300, 1e-6);
    CHECK_NEAR(lead.y[2], 50, 1e-6);
    target_menu_scroll(&menu, 25);                /* row centre exactly on the list top: hidden */
    CHECK(!target_menu_lead_line(&menu, 0).visible);
    target_menu_scroll(&menu, -1);
    CHECK(target_menu_lead_line(&menu, 0).visible);
    CHECK(!target_menu_lead_line(&menu, 99).visible);
}

static void check_selection(void) /* rows W31 W32 W33 */
{
    struct target_menu menu;
    struct touch_world_target targets[2] = {target(300, 300, 11, "Chair"), target(320, 400, 22, "Table")};
    struct target_menu_config cfg = config(1.0f);
    target_menu_build(&menu, &cfg, &METRICS, targets, 2);
    struct target_menu_selection chosen = target_menu_select(&menu, 1, true);
    CHECK_EQ(chosen.action, TARGET_MENU_ACTION_SELECT);
    CHECK_EQ(chosen.target->key, 22);
    CHECK_EQ(target_menu_select(&menu, 1, false).action, TARGET_MENU_ACTION_CLOSE); /* stale world */
    CHECK_EQ(target_menu_select(&menu, 2, true).action, TARGET_MENU_ACTION_NONE);
    CHECK_EQ(target_menu_select(&menu, -1, true).action, TARGET_MENU_ACTION_NONE);
}

static void check_pad_navigation(void) /* rows W34..W39 */
{
    struct target_menu menu;
    struct touch_world_target targets[3] = {target(300, 300, 1, "A"), target(320, 400, 2, "B"),
                                            target(340, 500, 3, "C")};
    struct target_menu_config cfg = config(1.0f);
    target_menu_build(&menu, &cfg, &METRICS, targets, 3);
    CHECK_EQ(target_menu_pad(&menu, TARGET_MENU_PAD_CONFIRM_DOWN).action, TARGET_MENU_ACTION_NONE);
    CHECK_EQ(target_menu_pad(&menu, TARGET_MENU_PAD_CONFIRM_UP).action, TARGET_MENU_ACTION_NONE); /* no focus */
    target_menu_move_focus(&menu, 1);
    CHECK_EQ(menu.focus, 0);
    target_menu_move_focus(&menu, 1);
    target_menu_move_focus(&menu, 1);
    target_menu_move_focus(&menu, 1);
    CHECK_EQ(menu.focus, 2);                       /* clamped, no wrap */
    target_menu_move_focus(&menu, -1);
    CHECK_EQ(menu.focus, 1);
    CHECK_EQ(target_menu_pad(&menu, TARGET_MENU_PAD_CONFIRM_UP).action, TARGET_MENU_ACTION_NONE); /* no down first */
    target_menu_pad(&menu, TARGET_MENU_PAD_CONFIRM_DOWN);
    struct target_menu_selection chosen = target_menu_pad(&menu, TARGET_MENU_PAD_CONFIRM_UP);
    CHECK_EQ(chosen.action, TARGET_MENU_ACTION_SELECT);
    CHECK_EQ(chosen.target->key, 2);
    CHECK_EQ(target_menu_pad(&menu, TARGET_MENU_PAD_CONFIRM_UP).action, TARGET_MENU_ACTION_NONE); /* consumed */
    CHECK_EQ(target_menu_pad(&menu, TARGET_MENU_PAD_CANCEL_UP).action, TARGET_MENU_ACTION_CLOSE);
}

static void check_first_focus_backwards_and_scroll_into_view(void) /* row W40 */
{
    struct target_menu menu;
    struct touch_world_target targets[16];
    struct target_menu_config cfg = config(1.0f);
    for (int index = 0; index < 16; ++index)
        targets[index] = target(300, 40 * index + 50, index + 1, "Obj");
    target_menu_build(&menu, &cfg, &METRICS, targets, 16);
    target_menu_move_focus(&menu, -1);
    CHECK_EQ(menu.focus, 15);
    CHECK_EQ(menu.scroll_y, 96);                   /* last row (750..800) visible in a 704 high list */
    for (int index = 0; index < 15; ++index)
        target_menu_move_focus(&menu, -1);
    CHECK_EQ(menu.focus, 0);
    CHECK_EQ(menu.scroll_y, 0);
}

static void check_errors_leave_menu_untouched(void) /* rows W41..W45 */
{
    struct target_menu menu;
    struct touch_world_target targets[17];
    struct target_menu_config cfg = config(1.0f);
    for (int index = 0; index < 17; ++index)
        targets[index] = target(10 * index, 10 * index, index, "T");
    memset(&menu, 0x5A, sizeof menu);
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, targets, 0), TARGET_MENU_EMPTY);
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, targets, 17), TARGET_MENU_TOO_MANY);
    CHECK_EQ(menu.count, 0x5A5A5A5A);
    struct target_menu_config bad = cfg;
    bad.game_size = 0;
    CHECK_EQ(target_menu_build(&menu, &bad, &METRICS, targets, 2), TARGET_MENU_BAD_GEOMETRY);
    bad = cfg;
    bad.density = NAN;
    CHECK_EQ(target_menu_build(&menu, &bad, &METRICS, targets, 2), TARGET_MENU_BAD_GEOMETRY);
    bad = cfg;
    bad.safe_area = (struct target_menu_rect){10, 10, 10, 700};
    CHECK_EQ(target_menu_build(&menu, &bad, &METRICS, targets, 2), TARGET_MENU_BAD_GEOMETRY);
    CHECK_EQ(target_menu_build(NULL, &cfg, &METRICS, targets, 2), TARGET_MENU_BAD_GEOMETRY);
}

static void check_single_target_and_oversize_name(void) /* rows W46 W47 */
{
    struct target_menu menu;
    struct touch_world_target one[1] = {target(300, 300, 1, "Solo")};
    struct touch_world_target big[2] = {target(100, 100, 1, ""), target(200, 200, 2, "x")};
    struct target_menu_config cfg = config(1.0f);
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, one, 1), TARGET_MENU_OK);
    CHECK_EQ(menu.count, 1);
    big[1].name_length = 4000; /* corrupt length: clamped to the 48 byte name buffer */
    memset(big[1].name, 'z', sizeof big[1].name);
    CHECK_EQ(target_menu_build(&menu, &cfg, &METRICS, big, 2), TARGET_MENU_OK);
    CHECK_EQ(menu.rows[1].label_length, 48);
}

int main(void)
{
    check_sort_order_and_labels();
    check_trim_boundary();
    check_right_side_layout();
    check_left_side_and_ties();
    check_width_limits_and_clamping();
    check_density_rounding();
    check_letterbox_scale();
    check_tall_list_scrolls();
    check_hit_testing();
    check_hit_test_follows_scroll();
    check_lead_lines();
    check_selection();
    check_pad_navigation();
    check_first_focus_backwards_and_scroll_into_view();
    check_errors_leave_menu_untouched();
    check_single_target_and_oversize_name();
    return check_finish("target_menu");
}
