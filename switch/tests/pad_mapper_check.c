/* Host check for pad_mapper (GamepadLayer.java port): response curve, pointer speed, acceleration,
 * slow modifier, camera (right stick orbits, D-pad pans), buttons, D-pad debounce, handheld vs docked. */
#include <math.h>

#include "check_support.h"
#include "pad_mapper.h"

struct recorder {
    struct pad_event log[64];
    int count;
};

static void record(void *user, const struct pad_event *event)
{
    struct recorder *recorder = user;
    if (recorder->count < 64)
        recorder->log[recorder->count++] = *event;
}

struct rig {
    struct recorder recorder;
    struct pad_mapper mapper;
    struct input_frame frame;
};

static void rig_init(struct rig *rig, enum input_mode mode)
{
    rig->recorder.count = 0;
    pad_mapper_init(&rig->mapper, (struct pad_sink){&rig->recorder, record});
    input_frame_clear(&rig->frame, 0);
    rig->frame.mode = mode;
}

static void step(struct rig *rig, uint64_t at)
{
    rig->frame.timestamp_ms = at;
    CHECK_EQ(pad_mapper_update(&rig->mapper, &rig->frame), INPUT_FRAME_OK);
}

static int count_kind(const struct rig *rig, enum pad_event_kind kind)
{
    int total = 0;
    for (int index = 0; index < rig->recorder.count; ++index)
        total += rig->recorder.log[index].kind == kind;
    return total;
}

static const struct pad_event *nth(const struct rig *rig, enum pad_event_kind kind, int n)
{
    static const struct pad_event missing = {.kind = (enum pad_event_kind)-1};
    for (int index = 0; index < rig->recorder.count; ++index)
        if (rig->recorder.log[index].kind == kind && n-- == 0)
            return &rig->recorder.log[index];
    return &missing;
}

static void check_normalize(void) /* rows P1..P5 */
{
    CHECK_NEAR(pad_normalize_axis(0.0f, 0.16f), 0.0, 1e-9);
    CHECK_NEAR(pad_normalize_axis(0.16f, 0.16f), 0.0, 1e-9);
    CHECK_NEAR(pad_normalize_axis(0.58f, 0.16f), 0.25, 1e-6);
    CHECK_NEAR(pad_normalize_axis(-0.58f, 0.16f), -0.25, 1e-6);
    CHECK_NEAR(pad_normalize_axis(1.0f, 0.16f), 1.0, 1e-9);
    CHECK_NEAR(pad_normalize_axis(0.15f, 0.05f), 0.0, 1e-9); /* flat raised to 0.16 */
    CHECK_NEAR(pad_normalize_axis(0.97f, 0.99f), 0.16, 1e-5); /* flat lowered to 0.95: (0.02/0.05)^2 */
    CHECK_NEAR(pad_normalize_axis(NAN, 0.16f), 0.0, 0.0);
    CHECK_NEAR(pad_normalize_axis(0.5f, INFINITY), 0.0, 0.0);
}

static void check_pointer_speed_and_direction(void) /* rows P6 P7 P8 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 1000); /* the first frame only sets the clock */
    rig.frame.left_stick.x = 1.0f;
    rig.frame.left_stick.y = -1.0f; /* libnx: -y is down on screen */
    step(&rig, 1050);
    const struct pad_event *warp = nth(&rig, PAD_EVENT_POINTER_WARP, 0);
    CHECK_NEAR(warp->x, 0.5 + 0.55 * 0.05, 1e-6);
    CHECK_NEAR(warp->y, 0.5 + 0.55 * 0.05, 1e-6);
}

static void check_dt_is_clamped_to_50_ms(void) /* row P9 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.left_stick.x = 1.0f;
    step(&rig, 5000);
    CHECK_NEAR(nth(&rig, PAD_EVENT_POINTER_WARP, 0)->x, 0.5 + 0.55 * 0.05, 1e-6);
}

static void check_pointer_clamps_to_screen(void) /* row P10 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.left_stick.x = 1.0f;
    for (uint64_t at = 50; at <= 5000; at += 50)
        step(&rig, at);
    CHECK_NEAR(rig.recorder.log[rig.recorder.count - 1].x, 0.998, 1e-6);
    rig.recorder.count = 0;
    rig.frame.left_stick.x = -1.0f;
    for (uint64_t at = 5050; at <= 15000; at += 50)
        step(&rig, at);
    CHECK_NEAR(rig.recorder.log[rig.recorder.count - 1].x, 0.002, 1e-6);
}

static void check_acceleration_ramps_caps_and_resets(void) /* rows P11 P12 P13 */
{
    struct rig rig;
    double previous_step = 0.0, previous_y = 0.5;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.left_stick.y = 1.0f; /* up */
    for (uint64_t at = 20; at <= 400; at += 20) { /* 19 frames: still inside the screen */
        step(&rig, at);
        double y = rig.recorder.log[rig.recorder.count - 1].y;
        CHECK(previous_y - y + 1e-9 >= previous_step); /* never slows down while held */
        previous_step = previous_y - y;
        previous_y = y;
    }
    CHECK(previous_step > 0.55 * 0.02 * 1.5);
    CHECK_NEAR(0.5 - rig.recorder.log[0].y, 0.55 * 0.02, 1e-6); /* the first step is unaccelerated */
    for (uint64_t at = 420; at <= 1200; at += 20)
        step(&rig, at); /* reaches the top edge, hold time keeps growing */
    rig.frame.left_stick.y = -1.0f; /* flip direction while held: still at the cap */
    step(&rig, 1220);
    CHECK_NEAR(rig.recorder.log[rig.recorder.count - 1].y - PAD_POINTER_MARGIN,
               0.55 * 0.02 * 2.0, 1e-5); /* literal cap 2.0, not the macro */
    CHECK_EQ(PAD_ACCEL_RAMP_MS, 500);
    double before_reset = rig.recorder.log[rig.recorder.count - 1].y;
    rig.frame.left_stick.y = 0.0f; /* centred: acceleration resets */
    step(&rig, 1240);
    rig.recorder.count = 0;
    rig.frame.left_stick.y = 1.0f;
    step(&rig, 1260);
    CHECK_NEAR(before_reset - rig.recorder.log[0].y, 0.55 * 0.02, 1e-6); /* unaccelerated again */
}

static void check_first_step_after_release_is_unaccelerated(void) /* row P13 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.left_stick.x = 1.0f;
    for (uint64_t at = 20; at <= 1000; at += 20)
        step(&rig, at);
    rig.frame.left_stick.x = 0.0f;
    step(&rig, 1020);
    rig.frame.left_stick.x = -1.0f;
    rig.recorder.count = 0;
    step(&rig, 1040);
    CHECK_NEAR(0.998 - rig.recorder.log[0].x, 0.55 * 0.02, 1e-6);
    step(&rig, 1060);
    CHECK(rig.recorder.log[0].x - rig.recorder.log[1].x > 0.55 * 0.02); /* ramping again */
}

static void check_slow_modifier(void) /* row P14 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    rig.frame.button_mask = INPUT_BUTTON_STICK_LEFT;
    rig.frame.left_stick.x = -1.0f;
    step(&rig, 0);
    for (uint64_t at = 20; at <= 1000; at += 20)
        step(&rig, at);
    double last = rig.recorder.log[rig.recorder.count - 1].x;
    double before = rig.recorder.log[rig.recorder.count - 2].x;
    CHECK_NEAR(before - last, 0.12 * 0.02, 1e-6); /* constant slow speed, no acceleration */
}

static void check_right_stick_orbits(void) /* rows P15 P16 P17, owner decision 2026-12-09 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.right_stick.x = 1.0f; /* right turns the same way as R */
    step(&rig, 20);
    const struct pad_event *camera = nth(&rig, PAD_EVENT_CAMERA, 0);
    CHECK_NEAR(camera->radians, 0.9 * 0.02, 1e-6);
    CHECK_NEAR(camera->dx, 0.0, 1e-9); /* the stick no longer pans */
    CHECK_NEAR(camera->dy, 0.0, 1e-9);
    CHECK_NEAR(camera->pitch, 0.0, 1e-9);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_POINTER_WARP), 1); /* camera input also warps (Java moving) */
    rig.recorder.count = 0;
    rig.frame.right_stick.x = -1.0f;
    step(&rig, 40);
    CHECK_NEAR(nth(&rig, PAD_EVENT_CAMERA, 0)->radians, -0.9 * 0.02, 1e-6);
    rig.recorder.count = 0;
    rig.frame.right_stick.x = 0.58f; /* squared response: 0.25 */
    step(&rig, 60);
    CHECK_NEAR(nth(&rig, PAD_EVENT_CAMERA, 0)->radians, 0.25 * 0.9 * 0.02, 1e-6);
    rig.recorder.count = 0;
    rig.frame.right_stick.x = 0.0f;
    rig.frame.right_stick.y = 1.0f; /* up: the sign the R3 chord had */
    step(&rig, 80);
    camera = nth(&rig, PAD_EVENT_CAMERA, 0);
    CHECK_NEAR(camera->pitch, -1.0 * 0.02, 1e-6);
    CHECK_NEAR(camera->radians, 0.0, 1e-9);
    CHECK_NEAR(camera->dx, 0.0, 1e-9);
    CHECK_NEAR(camera->dy, 0.0, 1e-9);
    rig.recorder.count = 0;
    rig.frame.right_stick.y = -1.0f;
    step(&rig, 100);
    CHECK_NEAR(nth(&rig, PAD_EVENT_CAMERA, 0)->pitch, 1.0 * 0.02, 1e-6);
}

static void check_right_stick_diagonal_and_the_shoulders_do_not_yaw(void)
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.right_stick.x = 1.0f;
    rig.frame.right_stick.y = 1.0f;
    step(&rig, 20);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CAMERA), 1); /* yaw and tilt travel in one event */
    CHECK_NEAR(nth(&rig, PAD_EVENT_CAMERA, 0)->radians, 0.9 * 0.02, 1e-6);
    CHECK_NEAR(nth(&rig, PAD_EVENT_CAMERA, 0)->pitch, -1.0 * 0.02, 1e-6);
    rig.recorder.count = 0;
    rig.frame.right_stick.y = 0.0f;
    rig.frame.button_mask = INPUT_BUTTON_R; /* the shoulders no longer yaw: only the stick does (owner 2026-12-09) */
    step(&rig, 40);
    CHECK_NEAR(nth(&rig, PAD_EVENT_CAMERA, 0)->radians, 0.9 * 0.02, 1e-6);
    rig.recorder.count = 0;
    rig.frame.right_stick.x = 0.0f;
    rig.frame.button_mask = INPUT_BUTTON_L;
    step(&rig, 60);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CAMERA), 0);
}

static void check_r3_adds_nothing_to_the_orbit(void) /* R3 centres the camera by its own event (owner 2026-12-10) */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_STICK_RIGHT;
    step(&rig, 20);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CAMERA), 0);
    rig.frame.right_stick.y = 1.0f; /* with R3 held the stick tilts exactly as without it */
    step(&rig, 40);
    CHECK_NEAR(nth(&rig, PAD_EVENT_CAMERA, 0)->pitch, -1.0 * 0.02, 1e-6);
    CHECK_NEAR(nth(&rig, PAD_EVENT_CAMERA, 0)->dy, 0.0, 1e-9);
}

static void check_right_stick_inside_the_dead_zone_is_silent(void)
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.right_stick.x = 0.1f;
    rig.frame.right_stick.y = -0.1f;
    step(&rig, 20);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CAMERA), 0);
}

static void check_zoom_and_the_shoulders_do_not_turn(void) /* rows P19 P20, owner decision 2026-12-09 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_R | INPUT_BUTTON_ZR;
    step(&rig, 20);
    CHECK_NEAR(nth(&rig, PAD_EVENT_CAMERA, 0)->zoom, 1.2 * 0.02, 1e-6);
    CHECK_NEAR(nth(&rig, PAD_EVENT_CAMERA, 0)->radians, 0.0, 1e-9); /* R no longer yaws */
    rig.recorder.count = 0;
    rig.frame.button_mask = INPUT_BUTTON_L | INPUT_BUTTON_ZL;
    step(&rig, 40);
    CHECK_NEAR(nth(&rig, PAD_EVENT_CAMERA, 0)->zoom, -1.2 * 0.02, 1e-6);
    CHECK_NEAR(nth(&rig, PAD_EVENT_CAMERA, 0)->radians, 0.0, 1e-9);
    rig.recorder.count = 0;
    rig.frame.button_mask = INPUT_BUTTON_ZL | INPUT_BUTTON_ZR;
    step(&rig, 60);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CAMERA), 0); /* opposite zooms cancel */
}

static void check_buttons_fire_on_press_only(void) /* rows P21..P27 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_A | INPUT_BUTTON_X | INPUT_BUTTON_B | INPUT_BUTTON_Y
        | INPUT_BUTTON_PLUS | INPUT_BUTTON_MINUS;
    step(&rig, 20);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CLICK), 2);
    CHECK(!nth(&rig, PAD_EVENT_CLICK, 0)->right);
    CHECK(nth(&rig, PAD_EVENT_CLICK, 1)->right);
    CHECK_NEAR(nth(&rig, PAD_EVENT_CLICK, 0)->x, 0.5, 1e-9);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_BACK), 1);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_KEY), 1); /* Minus pauses; Y asks for a speed, it is not a key (owner 2026-12-10) */
    CHECK_EQ(nth(&rig, PAD_EVENT_KEY, 0)->vk, PAD_VK_PAUSE_KEY);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_OPTIONS), 1); /* Plus opens Options */
    CHECK_EQ(count_kind(&rig, PAD_EVENT_SPEED), 1); /* Y asks for the next game speed */
    rig.recorder.count = 0;
    step(&rig, 40); /* still held: no repeat */
    CHECK_EQ(rig.recorder.count, 0);
    rig.frame.button_mask = 0;
    step(&rig, 60);
    rig.frame.button_mask = INPUT_BUTTON_A;
    step(&rig, 80);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CLICK), 1);
}

static void check_plus_opens_options_and_minus_pauses(void) /* rows P25 P26, owner decision 2026-12-09 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_PLUS;
    step(&rig, 20);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_OPTIONS), 1);
    CHECK_EQ(rig.recorder.count, 1); /* nothing else: no key, no warp */
    step(&rig, 40); /* held: no repeat, however long */
    step(&rig, 2000);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_OPTIONS), 1);
    rig.frame.button_mask = 0;
    step(&rig, 2020);
    rig.frame.button_mask = INPUT_BUTTON_PLUS; /* pressed again: Options again (no debounce) */
    step(&rig, 2040);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_OPTIONS), 2);
    rig.frame.button_mask = 0;
    step(&rig, 2060);
    rig.recorder.count = 0;
    rig.frame.button_mask = INPUT_BUTTON_MINUS;
    step(&rig, 2080);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_KEY), 1);
    CHECK_EQ(nth(&rig, PAD_EVENT_KEY, 0)->vk, 0x50);
    CHECK_EQ(rig.recorder.count, 1);
    step(&rig, 2100);
    step(&rig, 4000);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_KEY), 1); /* held: one pause toggle */
    rig.frame.button_mask = INPUT_BUTTON_PLUS | INPUT_BUTTON_MINUS; /* both in one frame: both fire */
    step(&rig, 4020);
    rig.frame.button_mask = 0;
    step(&rig, 4040);
    rig.recorder.count = 0;
    rig.frame.button_mask = INPUT_BUTTON_PLUS | INPUT_BUTTON_MINUS;
    step(&rig, 4060);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_OPTIONS), 1);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_KEY), 1);
}

/* Y asks for the next game speed and R3 asks to centre the camera: one event per press, none while held (spec 2026-12-10, criterion 1). */
static void press_twice_with_a_release(struct rig *rig, uint32_t button)
{
    rig->frame.button_mask = button;
    step(rig, 20);
    step(rig, 40);
    step(rig, 3000); /* held for seconds: still one */
    rig->frame.button_mask = 0;
    step(rig, 3020);
    rig->frame.button_mask = button; /* pressed again: another one, no debounce */
    step(rig, 3040);
}

static void check_y_asks_for_the_next_speed_on_press_only(void) /* row P45, owner decision 2026-12-10 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_Y;
    step(&rig, 20);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_SPEED), 1);
    CHECK_EQ(rig.recorder.count, 1); /* nothing else: no key, no pointer warp, no camera event */
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    press_twice_with_a_release(&rig, INPUT_BUTTON_Y);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_SPEED), 2);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_KEY), 0); /* the key of the speed is the recogniser's business */
}

static void check_r3_asks_to_centre_the_camera_on_press_only(void) /* row P46, owner decision 2026-12-10 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_STICK_RIGHT;
    step(&rig, 20);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CENTER), 1);
    CHECK_EQ(rig.recorder.count, 1); /* nothing else: no key, no pointer warp, no camera event */
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    press_twice_with_a_release(&rig, INPUT_BUTTON_STICK_RIGHT);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CENTER), 2);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_KEY), 0);
}

static void check_y_and_r3_in_one_frame_and_beside_the_sticks(void)
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_Y | INPUT_BUTTON_STICK_RIGHT;
    step(&rig, 20);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_SPEED), 1); /* both fire */
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CENTER), 1);
    CHECK_EQ(rig.recorder.count, 2);
    rig.frame.button_mask = 0;
    step(&rig, 40);
    rig.recorder.count = 0;
    rig.frame.right_stick.x = 1.0f; /* the right stick orbits... */
    step(&rig, 60);
    rig.frame.button_mask = INPUT_BUTTON_STICK_RIGHT; /* ...and R3 is pressed meanwhile */
    step(&rig, 80);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CENTER), 1);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CAMERA), 2); /* the orbit goes on, unchanged, in both frames */
    CHECK_NEAR(nth(&rig, PAD_EVENT_CAMERA, 1)->radians, 0.9 * 0.02, 1e-6);
    rig.frame.right_stick.x = 0.0f;
    rig.frame.button_mask = INPUT_BUTTON_STICK_LEFT | INPUT_BUTTON_Y; /* L3 (slow pointer) does not stop Y */
    rig.recorder.count = 0;
    step(&rig, 100);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_SPEED), 1);
}

static void check_shoulders_change_floors_on_press_only(void) /* row P18, owner decision 2026-12-09 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_R;
    step(&rig, 20);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_FLOOR), 1);
    CHECK_EQ(nth(&rig, PAD_EVENT_FLOOR, 0)->amount, 1); /* R: one floor up */
    CHECK_EQ(rig.recorder.count, 1); /* no camera event and no pointer warp from the button alone */
    step(&rig, 40);
    step(&rig, 3000); /* held for seconds: still one floor */
    CHECK_EQ(count_kind(&rig, PAD_EVENT_FLOOR), 1);
    rig.frame.button_mask = 0;
    step(&rig, 3020);
    rig.frame.button_mask = INPUT_BUTTON_L;
    step(&rig, 3040);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_FLOOR), 2);
    CHECK_EQ(nth(&rig, PAD_EVENT_FLOOR, 1)->amount, -1); /* L: one floor down */
    rig.frame.button_mask = 0;
    step(&rig, 3060);
    rig.recorder.count = 0;
    rig.frame.button_mask = INPUT_BUTTON_L | INPUT_BUTTON_R; /* both in one frame: both fire, the game nets zero */
    step(&rig, 3080);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_FLOOR), 2);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CAMERA), 0);
}

static void check_click_uses_pointer_position(void) /* row P28 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.left_stick.x = 1.0f;
    step(&rig, 50);
    rig.frame.left_stick.x = 0.0f;
    rig.frame.button_mask = INPUT_BUTTON_A;
    step(&rig, 100);
    CHECK_NEAR(nth(&rig, PAD_EVENT_CLICK, 0)->x, 0.5 + 0.55 * 0.05, 1e-6);
}

static void check_dpad_scroll_and_debounce(void) /* rows P29 P30 P31 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP;
    step(&rig, 1000);
    CHECK_EQ(nth(&rig, PAD_EVENT_SCROLL, 0)->amount, 1);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP | INPUT_BUTTON_DPAD_DOWN;
    step(&rig, 1149); /* a new press within 150 ms of the last scroll is ignored */
    CHECK_EQ(count_kind(&rig, PAD_EVENT_SCROLL), 1);
    rig.frame.button_mask = 0;
    step(&rig, 1160);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_DOWN;
    step(&rig, 1300);
    CHECK_EQ(nth(&rig, PAD_EVENT_SCROLL, 1)->amount, -1);
    rig.frame.button_mask = 0;
    step(&rig, 1310);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_DOWN;
    step(&rig, 1200); /* time went backwards: clamped to 1310, 10 ms after the last scroll */
    CHECK_EQ(count_kind(&rig, PAD_EVENT_SCROLL), 2);
    rig.frame.button_mask = 0;
    step(&rig, 1320);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_LEFT;
    step(&rig, 1500);
    rig.frame.button_mask = 0;
    step(&rig, 1510);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_RIGHT;
    step(&rig, 1700);
    CHECK_EQ(nth(&rig, PAD_EVENT_SCROLL, 2)->amount, 1);
    CHECK_EQ(nth(&rig, PAD_EVENT_SCROLL, 3)->amount, -1);
}

static const double PAN_STEP = 0.25 * 0.02; /* PAD_DPAD_PAN_RATE per second, one 20 ms frame */

static void check_dpad_pan_directions(void) /* acceptance criterion 2 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP;
    step(&rig, 20);
    const struct pad_event *pan = nth(&rig, PAD_EVENT_DPAD_PAN, 0);
    CHECK_NEAR(pan->dy, PAN_STEP, 1e-6); /* Up moves the camera the way stick up did */
    CHECK_NEAR(pan->dx, 0.0, 1e-9);
    CHECK_NEAR(pan->x, 0.5, 1e-9); /* the pointer position travels with the event */
    CHECK_NEAR(pan->y, 0.5, 1e-9);
    rig.frame.button_mask = 0; /* every direction starts its own ramp: the D-pad is let go in between */
    step(&rig, 40);
    rig.recorder.count = 0;
    rig.frame.button_mask = INPUT_BUTTON_DPAD_DOWN;
    step(&rig, 60);
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dy, -PAN_STEP, 1e-6);
    rig.frame.button_mask = 0;
    step(&rig, 80);
    rig.recorder.count = 0;
    rig.frame.button_mask = INPUT_BUTTON_DPAD_LEFT;
    step(&rig, 100);
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dx, PAN_STEP, 1e-6);
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dy, 0.0, 1e-9);
    rig.frame.button_mask = 0;
    step(&rig, 120);
    rig.recorder.count = 0;
    rig.frame.button_mask = INPUT_BUTTON_DPAD_RIGHT;
    step(&rig, 140);
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dx, -PAN_STEP, 1e-6);
}

static void check_dpad_pan_keeps_its_ramp_when_the_direction_changes(void)
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP;
    for (uint64_t at = 20; at <= 500; at += 20)
        step(&rig, at);
    rig.recorder.count = 0;
    rig.frame.button_mask = INPUT_BUTTON_DPAD_RIGHT; /* the thumb rolls from Up to Right without leaving the D-pad */
    step(&rig, 520);
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dx, -PAN_STEP * 2.0, 1e-6);
}

static void check_dpad_pan_diagonal_and_cancel(void)
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP | INPUT_BUTTON_DPAD_RIGHT;
    step(&rig, 20);
    const struct pad_event *pan = nth(&rig, PAD_EVENT_DPAD_PAN, 0);
    CHECK_NEAR(pan->dx, -PAN_STEP * 0.70710678, 1e-6);
    CHECK_NEAR(pan->dy, PAN_STEP * 0.70710678, 1e-6);
    CHECK_NEAR(hypot(pan->dx, pan->dy), PAN_STEP, 1e-6); /* as fast as one direction */
    rig.recorder.count = 0;
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP | INPUT_BUTTON_DPAD_DOWN;
    step(&rig, 40);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_LEFT | INPUT_BUTTON_DPAD_RIGHT;
    step(&rig, 60);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_DPAD_PAN), 0); /* opposite directions cancel */
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP | INPUT_BUTTON_DPAD_DOWN | INPUT_BUTTON_DPAD_LEFT;
    step(&rig, 80);
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dx, PAN_STEP, 1e-6); /* the free direction still pans */
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dy, 0.0, 1e-9);
}

static void check_dpad_pan_ramps_and_resets(void) /* acceptance criterion 3 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP;
    for (uint64_t at = 20; at <= 500; at += 20)
        step(&rig, at); /* 25 frames: 500 ms of hold are counted after the 25th */
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dy, PAN_STEP, 1e-6); /* the first step is unaccelerated */
    CHECK(nth(&rig, PAD_EVENT_DPAD_PAN, 12)->dy > nth(&rig, PAD_EVENT_DPAD_PAN, 1)->dy);
    rig.recorder.count = 0;
    step(&rig, 520);
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dy, PAN_STEP * 2.0, 1e-6); /* literal cap 2.0, not the macro */
    rig.recorder.count = 0;
    rig.frame.button_mask = 0;
    step(&rig, 540); /* released: the ramp restarts */
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP;
    step(&rig, 560);
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dy, PAN_STEP, 1e-6);
}

static void check_dpad_pan_ramp_follows_the_acceleration_preference(void)
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    pad_mapper_profile(&rig.mapper, 1.0f, 0.0f, PAD_STICK_DEADZONE); /* acceleration preference 0 */
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP;
    for (uint64_t at = 20; at <= 1000; at += 20)
        step(&rig, at);
    CHECK_NEAR(rig.recorder.log[rig.recorder.count - 1].dy, PAN_STEP, 1e-6); /* never ramps */
    pad_mapper_profile(&rig.mapper, 1.0f, 3.0f, PAD_STICK_DEADZONE); /* 300 %: the ramp is steeper */
    rig.recorder.count = 0;
    rig.frame.button_mask = 0;
    step(&rig, 1020);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP;
    for (uint64_t at = 1040; at <= 1540; at += 20)
        step(&rig, at);
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 25)->dy, PAN_STEP * 4.0, 1e-5); /* 1 + (2 - 1) * 1 * 3 */
}

static void check_dpad_pan_is_independent_of_pointer_and_clock(void)
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.left_stick.x = 1.0f; /* park the pointer at the right edge */
    for (uint64_t at = 50; at <= 5000; at += 50)
        step(&rig, at);
    rig.frame.left_stick.x = 0.0f;
    rig.recorder.count = 0;
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP;
    step(&rig, 5020);
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dy, PAN_STEP, 1e-6);
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->x, 0.998, 1e-6);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_POINTER_WARP), 0); /* panning does not warp the pointer */
    rig.recorder.count = 0;
    rig.frame.button_mask = 0;
    step(&rig, 5040);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP;
    step(&rig, 15000); /* a long stall: dt is clamped to 50 ms */
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dy, 0.25 * 0.05, 1e-6);
    rig.recorder.count = 0;
    step(&rig, 14000); /* time going backwards: no step */
    CHECK_EQ(count_kind(&rig, PAD_EVENT_DPAD_PAN), 0);
}

static void check_dpad_press_still_scrolls_once(void) /* acceptance criterion 4 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_DOWN;
    step(&rig, 20);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_SCROLL), 1);
    CHECK_EQ(nth(&rig, PAD_EVENT_SCROLL, 0)->amount, -1);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_DPAD_PAN), 1);
    step(&rig, 40);
    step(&rig, 60);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_SCROLL), 1); /* held: no second notch */
    CHECK_EQ(count_kind(&rig, PAD_EVENT_DPAD_PAN), 3); /* but the pan goes on */
}

static void check_dpad_pan_restarts_on_release_and_mode_change(void)
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP;
    for (uint64_t at = 20; at <= 600; at += 20)
        step(&rig, at);
    rig.frame.mode = INPUT_MODE_HANDHELD;
    rig.recorder.count = 0;
    step(&rig, 620);
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dy, PAN_STEP, 1e-6); /* a mode change restarts the ramp */
    for (uint64_t at = 640; at <= 1100; at += 20)
        step(&rig, at);
    pad_mapper_release(&rig.mapper);
    step(&rig, 1120); /* the first frame after a release only sets the clock */
    rig.recorder.count = 0;
    step(&rig, 1140);
    CHECK_NEAR(nth(&rig, PAD_EVENT_DPAD_PAN, 0)->dy, PAN_STEP, 1e-6); /* so does a controller release */
}

static void check_debounce_boundary(void) /* row P31 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP;
    step(&rig, 1000);
    rig.frame.button_mask = 0;
    step(&rig, 1010);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP;
    step(&rig, 1149);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_SCROLL), 1);
    rig.frame.button_mask = 0;
    step(&rig, 1150 - 1);
    rig.frame.button_mask = INPUT_BUTTON_DPAD_UP;
    step(&rig, 1150);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_SCROLL), 2);
}

static void check_handheld_rows(void) /* rows P32 P33 P34 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_HANDHELD);
    step(&rig, 0);
    rig.frame.left_stick.x = 1.0f;
    rig.frame.button_mask = INPUT_BUTTON_A | INPUT_BUTTON_B;
    step(&rig, 50);
    /* Owner 2026-12-06: Joy-Con and Pro Controller must work in handheld too, as on Android where the
     * gamepad pointer and the touch screen coexist. The stick moves the pointer and A clicks. */
    CHECK(count_kind(&rig, PAD_EVENT_POINTER_WARP) > 0);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CLICK), 1);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_BACK), 1);
    rig.frame.right_stick.x = 1.0f;
    step(&rig, 100);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CAMERA), 1);
}

static void check_handheld_right_click(void)
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_HANDHELD);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_X;
    step(&rig, 20);
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CLICK), 1);
    CHECK(rig.recorder.log[rig.recorder.count - 1].right);
}

static void check_mode_change_resets_acceleration(void) /* row P35 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.left_stick.x = -1.0f;
    for (uint64_t at = 20; at <= 800; at += 20)
        step(&rig, at);
    rig.frame.mode = INPUT_MODE_HANDHELD;
    step(&rig, 820);
    rig.frame.mode = INPUT_MODE_DOCKED;
    rig.recorder.count = 0;
    step(&rig, 840);
    step(&rig, 860);
    double first = rig.recorder.log[0].x - rig.recorder.log[1].x;
    CHECK(first < 0.55 * 0.02 * 1.1); /* unaccelerated again */
}

static void check_release_and_invalid_frames(void) /* rows P36 P37 */
{
    struct rig rig;
    rig_init(&rig, INPUT_MODE_DOCKED);
    step(&rig, 0);
    rig.frame.button_mask = INPUT_BUTTON_A;
    step(&rig, 20);
    pad_mapper_release(&rig.mapper);
    rig.recorder.count = 0;
    step(&rig, 40); /* A is still held: release forgot it, so it counts as a fresh press */
    CHECK_EQ(count_kind(&rig, PAD_EVENT_CLICK), 1);
    rig.frame.left_stick.x = 2.0f;
    rig.recorder.count = 0;
    CHECK_EQ(pad_mapper_update(&rig.mapper, &rig.frame), INPUT_FRAME_BAD_VALUE);
    CHECK_EQ(rig.recorder.count, 0);
}

int main(void)
{
    check_normalize();
    check_pointer_speed_and_direction();
    check_dt_is_clamped_to_50_ms();
    check_pointer_clamps_to_screen();
    check_acceleration_ramps_caps_and_resets();
    check_first_step_after_release_is_unaccelerated();
    check_slow_modifier();
    check_right_stick_orbits();
    check_right_stick_diagonal_and_the_shoulders_do_not_yaw();
    check_r3_adds_nothing_to_the_orbit();
    check_right_stick_inside_the_dead_zone_is_silent();
    check_zoom_and_the_shoulders_do_not_turn();
    check_buttons_fire_on_press_only();
    check_plus_opens_options_and_minus_pauses();
    check_y_asks_for_the_next_speed_on_press_only();
    check_r3_asks_to_centre_the_camera_on_press_only();
    check_y_and_r3_in_one_frame_and_beside_the_sticks();
    check_shoulders_change_floors_on_press_only();
    check_click_uses_pointer_position();
    check_dpad_scroll_and_debounce();
    check_dpad_pan_directions();
    check_dpad_pan_keeps_its_ramp_when_the_direction_changes();
    check_dpad_pan_diagonal_and_cancel();
    check_dpad_pan_ramps_and_resets();
    check_dpad_pan_ramp_follows_the_acceleration_preference();
    check_dpad_pan_is_independent_of_pointer_and_clock();
    check_dpad_press_still_scrolls_once();
    check_dpad_pan_restarts_on_release_and_mode_change();
    check_debounce_boundary();
    check_handheld_rows();
    check_handheld_right_click();
    check_mode_change_resets_acceleration();
    check_release_and_invalid_frames();
    return check_finish("pad_mapper");
}
