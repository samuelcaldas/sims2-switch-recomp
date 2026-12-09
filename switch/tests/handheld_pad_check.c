/* Host check for the controller in handheld mode, end to end: a pad frame with no finger on the screen
 * goes through input_session (touch recogniser tick, pad mapper, bridge) to the runtime port. The runtime
 * is a recording fake. This is the Joy-Con / Pro Controller path the console run of 2026-12-06 reported
 * as not working; the unit checks of pad_mapper alone never drove the recogniser behind the click. */
#include <math.h>
#include <string.h>

#include "check_support.h"
#include "input_session.h"

enum entry_kind { ENTRY_WARP, ENTRY_BUTTON, ENTRY_KEY, ENTRY_OTHER, ENTRY_PAN, ENTRY_ORBIT, ENTRY_SCROLL };

#define LOG_CAPACITY 128
#define TICK_MS 8u

struct entry {
    enum entry_kind kind;
    int first;
    int second;
};

struct recorder {
    struct entry entries[LOG_CAPACITY];
    int count;
};

static void log_entry(void *user, enum entry_kind kind, int first, int second)
{
    struct recorder *recorder = user;
    if (recorder->count < LOG_CAPACITY)
        recorder->entries[recorder->count] = (struct entry){kind, first, second};
    ++recorder->count;
}

static void port_screen_size(void *user, int *width, int *height) { (void)user; *width = 1280; *height = 720; }
static void port_cursor(void *user, uint32_t *x, uint32_t *y) { (void)user; *x = 640; *y = 360; }
static void port_intent(void *user) { log_entry(user, ENTRY_OTHER, 0, 0); }
static void port_move(void *user, int dx, int dy) { log_entry(user, ENTRY_OTHER, dx, dy); }
static void port_warp(void *user, int x, int y) { log_entry(user, ENTRY_WARP, x, y); }
static void port_button(void *user, int button, bool down) { log_entry(user, ENTRY_BUTTON, button, down); }
static void port_wheel(void *user, int units) { log_entry(user, ENTRY_OTHER, units, 0); }
static void port_key(void *user, uint32_t vk, bool down) { log_entry(user, ENTRY_KEY, (int)vk, down); }
static void port_contact(void *user, bool active) { (void)user; (void)active; }
/* A camera call is logged twice: ENTRY_PAN (dx, dy) and ENTRY_ORBIT (radians, pitch), in hundred-thousandths. */
static bool port_camera(void *user, float dx, float dy, float radians, float zoom, float pitch)
{
    (void)zoom;
    log_entry(user, ENTRY_PAN, (int)lroundf(dx * 100000.0f), (int)lroundf(dy * 100000.0f));
    log_entry(user, ENTRY_ORBIT, (int)lroundf(radians * 100000.0f), (int)lroundf(pitch * 100000.0f));
    return true;
}
static bool port_pan(void *user, float a, float b, float c, float d)
{ (void)user; (void)a; (void)b; (void)c; (void)d; return true; }
static bool port_pan_cas(void *user, float dy) { (void)user; (void)dy; return true; }
static bool port_scroll(void *user, int x, int y, int amount, unsigned context, uint64_t size, unsigned epoch)
{ (void)x; (void)y; (void)context; (void)size; (void)epoch; log_entry(user, ENTRY_SCROLL, amount, 0); return true; }
static bool port_fling(void *user, int x, int y, int amount, unsigned context, uint64_t size, unsigned epoch,
                       uint64_t owner)
{ (void)user; (void)x; (void)y; (void)amount; (void)context; (void)size; (void)epoch; (void)owner; return true; }
static void port_stop_fling(void *user) { (void)user; }
static bool port_catalog(void *user, int x, int y, unsigned context, uint64_t size, unsigned epoch)
{ (void)user; (void)x; (void)y; (void)context; (void)size; (void)epoch; return true; }
static bool port_clear_catalog(void *user) { (void)user; return true; }

static struct runtime_input_port fake_port(struct recorder *recorder)
{
    return (struct runtime_input_port){recorder, port_screen_size, port_cursor, port_intent, port_move, port_warp,
                                       port_button, port_wheel, port_key, port_contact, port_camera, port_pan,
                                       port_pan_cas, port_scroll, port_fling, port_stop_fling, port_catalog,
                                       port_clear_catalog};
}

/* Everything under the pointer is original UI, the game is on a menu screen. */
static uint32_t world_context(void *user) { (void)user; return TOUCH_CONTEXT_TOWN; }
static uint64_t world_tool(void *user) { (void)user; return 0; }
static uint64_t world_size(void *user) { (void)user; return (uint64_t)720 << 32 | 1280u; }
static uint64_t world_epoch(void *user) { (void)user; return 1; }
static uint64_t world_owner(void *user) { (void)user; return 0; }
static bool world_rewards(void *user) { (void)user; return false; }
static uint32_t world_hit(void *user, float x, float y) { (void)x; (void)y; return *(uint32_t *)user; }
static bool world_pick(void *user, float x, float y, float diameter, struct touch_pick *out)
{ (void)user; (void)diameter; *out = (struct touch_pick){TOUCH_KIND_UI, x, y}; return true; }
static int world_targets(void *user, float x, float y, int radius, struct touch_world_target *out, int max)
{ (void)user; (void)x; (void)y; (void)radius; (void)out; (void)max; return 0; }
static bool world_confirm(void *user, int x, int y, int64_t key)
{ (void)user; (void)x; (void)y; (void)key; return false; }

static struct touch_world fake_world(uint32_t *hit_kind)
{
    return (struct touch_world){hit_kind, world_context, world_tool, world_size, world_epoch, world_owner,
                                world_rewards, world_hit, world_pick, world_targets, world_confirm};
}

struct rig {
    struct recorder recorder;
    struct input_session session;
    uint64_t now_ms;
    uint32_t hit_kind; /* what the fake game says is under the pointer */
};

static void rig_init(struct rig *rig)
{
    struct runtime_input_port port;
    struct touch_world world;
    struct preferences preferences;
    memset(rig, 0, sizeof *rig);
    rig->hit_kind = TOUCH_KIND_UI;
    world = fake_world(&rig->hit_kind);
    port = fake_port(&rig->recorder);
    preferences_defaults(&preferences);
    input_session_init(&rig->session, &port, NULL, &world, &preferences, 1280, 720);
    rig->now_ms = 1000;
}

/* One 8 ms tick of the input pump with the given pad state and no finger on the screen. */
static void tick_sticks(struct rig *rig, enum input_mode mode, uint32_t buttons, struct stick_vector left,
                        struct stick_vector right)
{
    struct input_frame frame;
    input_frame_clear(&frame, rig->now_ms);
    frame.mode = mode;
    frame.button_mask = buttons;
    frame.left_stick = left;
    frame.right_stick = right;
    CHECK_EQ(input_session_update(&rig->session, &frame), INPUT_FRAME_OK);
    rig->now_ms += TICK_MS;
}

static void tick(struct rig *rig, enum input_mode mode, uint32_t buttons, float stick_x, float stick_y)
{
    tick_sticks(rig, mode, buttons, (struct stick_vector){stick_x, stick_y}, (struct stick_vector){0.0f, 0.0f});
}

static void idle_for(struct rig *rig, enum input_mode mode, uint64_t milliseconds)
{
    for (uint64_t spent = 0; spent < milliseconds; spent += TICK_MS)
        tick(rig, mode, 0, 0.0f, 0.0f);
}

static int count_kind(const struct rig *rig, enum entry_kind kind, int first, int second)
{
    int total = 0;
    for (int index = 0; index < rig->recorder.count && index < LOG_CAPACITY; ++index)
        total += rig->recorder.entries[index].kind == kind && rig->recorder.entries[index].first == first
              && rig->recorder.entries[index].second == second;
    return total;
}

static int count_any(const struct rig *rig, enum entry_kind kind)
{
    int total = 0;
    for (int index = 0; index < rig->recorder.count && index < LOG_CAPACITY; ++index)
        total += rig->recorder.entries[index].kind == kind;
    return total;
}

static void the_left_stick_moves_the_pointer_in_handheld_mode(void)
{
    struct rig rig;
    rig_init(&rig);
    for (int frames = 0; frames < 20; ++frames)
        tick(&rig, INPUT_MODE_HANDHELD, 0, 1.0f, 0.0f);
    CHECK(count_any(&rig, ENTRY_WARP) > 0);
}

static void a_press_clicks_the_left_button_in_handheld_mode(void)
{
    struct rig rig;
    rig_init(&rig);
    idle_for(&rig, INPUT_MODE_HANDHELD, 100);
    tick(&rig, INPUT_MODE_HANDHELD, INPUT_BUTTON_A, 0.0f, 0.0f);
    idle_for(&rig, INPUT_MODE_HANDHELD, 800);
    CHECK_EQ(count_kind(&rig, ENTRY_BUTTON, 0, 1), 1);
    CHECK_EQ(count_kind(&rig, ENTRY_BUTTON, 0, 0), 1);
}

static void a_held_a_button_still_clicks_once(void)
{
    struct rig rig;
    rig_init(&rig);
    for (int frames = 0; frames < 30; ++frames)
        tick(&rig, INPUT_MODE_HANDHELD, INPUT_BUTTON_A, 0.0f, 0.0f);
    idle_for(&rig, INPUT_MODE_HANDHELD, 800);
    CHECK_EQ(count_kind(&rig, ENTRY_BUTTON, 0, 1), 1);
}

static void x_clicks_the_right_button_in_handheld_mode(void)
{
    struct rig rig;
    rig_init(&rig);
    idle_for(&rig, INPUT_MODE_HANDHELD, 100);
    tick(&rig, INPUT_MODE_HANDHELD, INPUT_BUTTON_X, 0.0f, 0.0f);
    idle_for(&rig, INPUT_MODE_HANDHELD, 800);
    CHECK_EQ(count_kind(&rig, ENTRY_BUTTON, 1, 1), 1);
    CHECK_EQ(count_kind(&rig, ENTRY_BUTTON, 1, 0), 1);
}

static void the_same_clicks_work_in_docked_mode(void)
{
    struct rig rig;
    rig_init(&rig);
    idle_for(&rig, INPUT_MODE_DOCKED, 100);
    tick(&rig, INPUT_MODE_DOCKED, INPUT_BUTTON_A, 0.0f, 0.0f);
    idle_for(&rig, INPUT_MODE_DOCKED, 800);
    CHECK_EQ(count_kind(&rig, ENTRY_BUTTON, 0, 1), 1);
    CHECK_EQ(count_kind(&rig, ENTRY_BUTTON, 0, 0), 1);
}

/* Camera controls (spec 2026-12-09): the D-pad pans except over a list, the right stick orbits. */
static void the_dpad_pans_the_camera_over_the_world(void)
{
    struct rig rig;
    for (enum input_mode mode = INPUT_MODE_HANDHELD; mode <= INPUT_MODE_DOCKED; ++mode) {
        rig_init(&rig);
        rig.hit_kind = TOUCH_KIND_WORLD;
        idle_for(&rig, mode, 40);
        for (int frames = 0; frames < 20; ++frames)
            tick(&rig, mode, INPUT_BUTTON_DPAD_RIGHT, 0.0f, 0.0f);
        CHECK(count_any(&rig, ENTRY_PAN) >= 19);
        for (int index = 0; index < rig.recorder.count && index < LOG_CAPACITY; ++index) {
            if (rig.recorder.entries[index].kind != ENTRY_PAN)
                continue;
            CHECK(rig.recorder.entries[index].first < 0); /* Right moves the camera the way stick right did */
            CHECK_EQ(rig.recorder.entries[index].second, 0);
        }
    }
}

static void the_dpad_keeps_scrolling_lists_and_does_not_pan_them(void)
{
    struct rig rig;
    rig_init(&rig);
    rig.hit_kind = TOUCH_KIND_UI | TOUCH_KIND_NATIVE_SCROLL;
    idle_for(&rig, INPUT_MODE_DOCKED, 40);
    for (int frames = 0; frames < 20; ++frames)
        tick(&rig, INPUT_MODE_DOCKED, INPUT_BUTTON_DPAD_DOWN, 0.0f, 0.0f);
    CHECK_EQ(count_kind(&rig, ENTRY_SCROLL, -1, 0), 1); /* one notch for the press, as before */
    CHECK_EQ(count_any(&rig, ENTRY_PAN), 0);
}

static void the_dpad_pans_over_plain_ui_as_the_right_stick_did(void)
{
    struct rig rig;
    rig_init(&rig);
    rig.hit_kind = TOUCH_KIND_UI;
    idle_for(&rig, INPUT_MODE_DOCKED, 40);
    for (int frames = 0; frames < 20; ++frames)
        tick(&rig, INPUT_MODE_DOCKED, INPUT_BUTTON_DPAD_UP, 0.0f, 0.0f);
    CHECK(count_any(&rig, ENTRY_PAN) >= 19);
}

static void the_right_stick_orbits_and_no_longer_pans(void)
{
    struct rig rig;
    rig_init(&rig);
    rig.hit_kind = TOUCH_KIND_WORLD;
    idle_for(&rig, INPUT_MODE_DOCKED, 40);
    for (int frames = 0; frames < 20; ++frames)
        tick_sticks(&rig, INPUT_MODE_DOCKED, 0, (struct stick_vector){0.0f, 0.0f}, (struct stick_vector){1.0f, 1.0f});
    CHECK(count_any(&rig, ENTRY_ORBIT) >= 19);
    for (int index = 0; index < rig.recorder.count && index < LOG_CAPACITY; ++index) {
        const struct entry *entry = &rig.recorder.entries[index];
        if (entry->kind == ENTRY_PAN) {
            CHECK_EQ(entry->first, 0); /* the stick moved no camera position */
            CHECK_EQ(entry->second, 0);
        }
        if (entry->kind == ENTRY_ORBIT) {
            CHECK(entry->first > 0); /* yaw to the right */
            CHECK(entry->second < 0); /* tilt: the sign the R3 chord had for stick up */
        }
    }
}

int main(void)
{
    the_left_stick_moves_the_pointer_in_handheld_mode();
    a_press_clicks_the_left_button_in_handheld_mode();
    a_held_a_button_still_clicks_once();
    x_clicks_the_right_button_in_handheld_mode();
    the_same_clicks_work_in_docked_mode();
    the_dpad_pans_the_camera_over_the_world();
    the_dpad_keeps_scrolling_lists_and_does_not_pan_them();
    the_dpad_pans_over_plain_ui_as_the_right_stick_did();
    the_right_stick_orbits_and_no_longer_pans();
    return check_finish("handheld_pad");
}
