/* Host check for the desktop wiring: input_bridge_desktop (runtime guards, finger release on a mouse
 * press), input_session_update_desktop (both modes) and desktop_feed (raw HID read to session, first
 * use logged once). The runtime is a recording fake; no USB device was used. */
#include <string.h>

#include "check_support.h"
#include "desktop_feed.h"
#include "input_session.h"

enum entry_kind { ENTRY_INTENT, ENTRY_MOVE, ENTRY_WARP, ENTRY_BUTTON, ENTRY_WHEEL, ENTRY_KEY };

struct entry {
    enum entry_kind kind;
    int first;
    int second;
};

#define LOG_CAPACITY 64

struct recorder {
    struct entry entries[LOG_CAPACITY];
    int count;
};

static struct recorder *recorder_of(void *user) { return user; }

static void log_entry(void *user, enum entry_kind kind, int first, int second)
{
    struct recorder *recorder = recorder_of(user);
    if (recorder->count < LOG_CAPACITY)
        recorder->entries[recorder->count] = (struct entry){kind, first, second};
    ++recorder->count;
}

static void port_screen_size(void *user, int *width, int *height) { (void)user; *width = 1280; *height = 720; }
static void port_cursor(void *user, uint32_t *x, uint32_t *y) { (void)user; *x = 640; *y = 360; }
static void port_intent(void *user) { log_entry(user, ENTRY_INTENT, 0, 0); }
static void port_move(void *user, int dx, int dy) { log_entry(user, ENTRY_MOVE, dx, dy); }
static void port_warp(void *user, int x, int y) { log_entry(user, ENTRY_WARP, x, y); }
static void port_button(void *user, int button, bool down) { log_entry(user, ENTRY_BUTTON, button, down); }
static void port_wheel(void *user, int units) { log_entry(user, ENTRY_WHEEL, units, 0); }
static void port_key(void *user, uint32_t vk, bool down) { log_entry(user, ENTRY_KEY, (int)vk, down); }
static void port_contact(void *user, bool active) { (void)user; (void)active; }
static bool port_camera(void *user, float a, float b, float c, float d, float e)
{ (void)user; (void)a; (void)b; (void)c; (void)d; (void)e; return true; }
static bool port_pan(void *user, float a, float b, float c, float d)
{ (void)user; (void)a; (void)b; (void)c; (void)d; return true; }
static bool port_pan_cas(void *user, float dy) { (void)user; (void)dy; return true; }
static bool port_scroll(void *user, int x, int y, int amount, unsigned context, uint64_t size, unsigned epoch)
{ (void)user; (void)x; (void)y; (void)amount; (void)context; (void)size; (void)epoch; return true; }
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

/* A world where everything under a finger is original UI in the town context. */
static uint32_t world_context(void *user) { (void)user; return TOUCH_CONTEXT_TOWN; }
static uint64_t world_tool(void *user) { (void)user; return 0; }
static uint64_t world_size(void *user) { (void)user; return (uint64_t)720 << 32 | 1280u; }
static uint64_t world_epoch(void *user) { (void)user; return 1; }
static uint64_t world_owner(void *user) { (void)user; return 0; }
static bool world_rewards(void *user) { (void)user; return false; }
static uint32_t world_hit(void *user, float x, float y) { (void)user; (void)x; (void)y; return TOUCH_KIND_UI; }
static bool world_pick(void *user, float x, float y, float diameter, struct touch_pick *out)
{ (void)user; (void)diameter; *out = (struct touch_pick){TOUCH_KIND_UI, x, y}; return true; }
static int world_targets(void *user, float x, float y, int radius, struct touch_world_target *out, int max)
{ (void)user; (void)x; (void)y; (void)radius; (void)out; (void)max; return 0; }
static bool world_confirm(void *user, int x, int y, int64_t key)
{ (void)user; (void)x; (void)y; (void)key; return false; }

static struct touch_world fake_world(void)
{
    return (struct touch_world){NULL, world_context, world_tool, world_size, world_epoch, world_owner,
                                world_rewards, world_hit, world_pick, world_targets, world_confirm};
}

/* ---- bridge desktop sink ---- */

struct bridge_rig {
    struct recorder recorder;
    struct input_bridge bridge;
    struct touch_recognizer recognizer;
    struct desktop_sink sink;
};

static void bridge_rig_init(struct bridge_rig *rig, bool with_recognizer)
{
    struct runtime_input_port port;
    struct touch_world world = fake_world();
    struct touch_config config;
    memset(rig, 0, sizeof *rig);
    port = fake_port(&rig->recorder);
    input_bridge_init(&rig->bridge, &port, NULL, 1280.0f, 720.0f);
    touch_config_default(&config, 1280, 720);
    touch_recognizer_init(&rig->recognizer, &config, &world, input_bridge_touch_sink(&rig->bridge));
    if (with_recognizer)
        input_bridge_attach_recognizer(&rig->bridge, &rig->recognizer);
    rig->sink = input_bridge_desktop_sink(&rig->bridge);
}

static void expect_entry(const struct recorder *recorder, int index, enum entry_kind kind, int first, int second)
{
    CHECK(index < recorder->count && index < LOG_CAPACITY);
    if (index >= recorder->count || index >= LOG_CAPACITY)
        return;
    CHECK_EQ(recorder->entries[index].kind, kind);
    CHECK_EQ(recorder->entries[index].first, first);
    CHECK_EQ(recorder->entries[index].second, second);
}

static void relative_moves_announce_pointer_intent_only_when_they_move(void)
{
    struct bridge_rig rig;
    bridge_rig_init(&rig, true);
    rig.sink.mouse_move(rig.sink.user, 3, -2);
    CHECK_EQ(rig.recorder.count, 2);
    expect_entry(&rig.recorder, 0, ENTRY_INTENT, 0, 0);
    expect_entry(&rig.recorder, 1, ENTRY_MOVE, 3, -2);
    rig.recorder.count = 0;
    rig.sink.mouse_move(rig.sink.user, 0, 0);
    CHECK_EQ(rig.recorder.count, 1);
    expect_entry(&rig.recorder, 0, ENTRY_MOVE, 0, 0);
}

static void button_presses_announce_intent_for_indices_0_to_7_only(void)
{
    struct bridge_rig rig;
    bridge_rig_init(&rig, true);
    rig.sink.mouse_button(rig.sink.user, 1, true);
    CHECK_EQ(rig.recorder.count, 2);
    expect_entry(&rig.recorder, 0, ENTRY_INTENT, 0, 0);
    expect_entry(&rig.recorder, 1, ENTRY_BUTTON, 1, 1);
    rig.recorder.count = 0;
    rig.sink.mouse_button(rig.sink.user, 1, false);
    CHECK_EQ(rig.recorder.count, 1);
    expect_entry(&rig.recorder, 0, ENTRY_BUTTON, 1, 0);
    rig.recorder.count = 0;
    rig.sink.mouse_button(rig.sink.user, 9, true);
    rig.sink.mouse_button(rig.sink.user, -1, true);
    CHECK_EQ(rig.recorder.count, 2);
    expect_entry(&rig.recorder, 0, ENTRY_BUTTON, 9, 1);
    expect_entry(&rig.recorder, 1, ENTRY_BUTTON, -1, 1);
}

static void wheel_announces_intent_only_when_it_turns(void)
{
    struct bridge_rig rig;
    bridge_rig_init(&rig, true);
    rig.sink.mouse_wheel(rig.sink.user, -240);
    CHECK_EQ(rig.recorder.count, 2);
    expect_entry(&rig.recorder, 0, ENTRY_INTENT, 0, 0);
    expect_entry(&rig.recorder, 1, ENTRY_WHEEL, -240, 0);
    rig.recorder.count = 0;
    rig.sink.mouse_wheel(rig.sink.user, 0);
    CHECK_EQ(rig.recorder.count, 1);
    expect_entry(&rig.recorder, 0, ENTRY_WHEEL, 0, 0);
}

static void keys_outside_1_to_255_never_reach_the_runtime(void)
{
    struct bridge_rig rig;
    bridge_rig_init(&rig, true);
    rig.sink.key(rig.sink.user, 0, true);
    rig.sink.key(rig.sink.user, 256, true);
    rig.sink.key(rig.sink.user, 0xFFFFFFFFu, false);
    CHECK_EQ(rig.recorder.count, 0);
    rig.sink.key(rig.sink.user, 1, true);
    rig.sink.key(rig.sink.user, 255, false);
    CHECK_EQ(rig.recorder.count, 2);
    expect_entry(&rig.recorder, 0, ENTRY_KEY, 1, 1);
    expect_entry(&rig.recorder, 1, ENTRY_KEY, 255, 0);
}

static void a_mouse_press_first_releases_a_held_finger_button(void)
{
    struct bridge_rig rig;
    bridge_rig_init(&rig, true);
    rig.recognizer.flag.held = true;
    rig.sink.mouse_button(rig.sink.user, 0, true);
    CHECK_EQ(rig.recorder.count, 3);
    expect_entry(&rig.recorder, 0, ENTRY_BUTTON, 0, 0); /* the finger's button goes up first */
    expect_entry(&rig.recorder, 1, ENTRY_INTENT, 0, 0);
    expect_entry(&rig.recorder, 2, ENTRY_BUTTON, 0, 1);
    CHECK(!rig.recognizer.flag.held);
    rig.recorder.count = 0;
    rig.sink.mouse_button(rig.sink.user, 0, false);
    rig.sink.mouse_button(rig.sink.user, 0, true);
    CHECK_EQ(rig.recorder.count, 3); /* nothing owns the cursor any more: no second release */
}

static void a_pending_click_or_a_stream_counts_as_owning_the_cursor(void)
{
    struct bridge_rig rig;
    bridge_rig_init(&rig, true);
    rig.recognizer.pending.active = true;
    rig.sink.mouse_button(rig.sink.user, 2, true);
    CHECK(!rig.recognizer.pending.active);
    rig.recognizer.flag.stream = true;
    rig.sink.mouse_button(rig.sink.user, 2, true);
    CHECK(!rig.recognizer.flag.stream);
}

static void a_mouse_release_or_an_idle_recogniser_leaves_the_finger_alone(void)
{
    struct bridge_rig rig;
    bridge_rig_init(&rig, true);
    rig.recognizer.flag.held = true;
    rig.sink.mouse_button(rig.sink.user, 0, false); /* an up edge never takes the cursor */
    CHECK(rig.recognizer.flag.held);
    CHECK_EQ(rig.recorder.count, 1);
    bridge_rig_init(&rig, true);
    rig.sink.mouse_button(rig.sink.user, 0, true);
    CHECK_EQ(rig.recorder.count, 2); /* intent and button only */
}

static void a_bridge_without_a_recogniser_still_forwards_the_press(void)
{
    struct bridge_rig rig;
    bridge_rig_init(&rig, false);
    rig.recognizer.flag.held = true;
    rig.sink.mouse_button(rig.sink.user, 0, true);
    CHECK_EQ(rig.recorder.count, 2);
    CHECK(rig.recognizer.flag.held);
}

/* ---- session ---- */

struct session_rig {
    struct recorder recorder;
    struct input_session session;
};

static void session_rig_init(struct session_rig *rig)
{
    struct runtime_input_port port;
    struct touch_world world = fake_world();
    struct preferences preferences;
    memset(rig, 0, sizeof *rig);
    port = fake_port(&rig->recorder);
    preferences_defaults(&preferences);
    input_session_init(&rig->session, &port, NULL, &world, &preferences, 1280, 720);
}

static struct input_frame touch_frame(uint64_t at, enum input_mode mode, bool finger_down)
{
    struct input_frame frame;
    input_frame_clear(&frame, at);
    frame.mode = mode;
    if (finger_down)
        input_frame_add_touch(&frame, 1, 100.0f, 100.0f);
    return frame;
}

static void step(struct session_rig *rig, uint64_t at, enum input_mode mode, bool finger_down)
{
    struct input_frame frame = touch_frame(at, mode, finger_down);
    CHECK_EQ(input_session_update(&rig->session, &frame), INPUT_FRAME_OK);
}

static int count_entries(const struct recorder *recorder, enum entry_kind kind, int first, int second)
{
    int total = 0;
    for (int index = 0; index < recorder->count && index < LOG_CAPACITY; ++index)
        total += recorder->entries[index].kind == kind && recorder->entries[index].first == first
            && recorder->entries[index].second == second;
    return total;
}

static struct desktop_frame quiet_desktop_frame(void)
{
    struct desktop_frame frame;
    memset(&frame, 0, sizeof frame);
    frame.keyboard_connected = frame.mouse_connected = true;
    return frame;
}

static struct desktop_frame desktop_frame_with_key(unsigned usage)
{
    struct desktop_frame frame;
    memset(&frame, 0, sizeof frame);
    frame.keyboard_connected = frame.mouse_connected = true;
    frame.key_bits[usage / 64] |= 1ull << (usage % 64);
    return frame;
}

static void desktop_events_flow_in_handheld_and_docked_mode(void)
{
    struct session_rig rig;
    struct desktop_frame frame = desktop_frame_with_key(DESKTOP_USAGE_A);
    session_rig_init(&rig);
    step(&rig, 0, INPUT_MODE_HANDHELD, false);
    CHECK_EQ(input_session_update_desktop(&rig.session, &frame), DESKTOP_SOURCE_KEYBOARD);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_KEY, 'A', 1), 1);
    step(&rig, 100, INPUT_MODE_DOCKED, false); /* the mode change must not drop or repeat the held key */
    frame.mouse_dx = 4;
    frame.mouse_dy = 5;
    CHECK_EQ(input_session_update_desktop(&rig.session, &frame), DESKTOP_SOURCE_MOUSE);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_MOVE, 4, 5), 1);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_KEY, 'A', 1), 1);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_KEY, 'A', 0), 0);
}

static void a_mouse_press_cancels_the_click_a_finger_tap_had_scheduled(void)
{
    struct session_rig control, rig;
    struct desktop_frame frame;
    memset(&frame, 0, sizeof frame);
    frame.mouse_connected = true;
    session_rig_init(&control);
    step(&control, 1000, INPUT_MODE_HANDHELD, true);
    step(&control, 1100, INPUT_MODE_HANDHELD, false);
    step(&control, 1150, INPUT_MODE_HANDHELD, false);
    CHECK_EQ(count_entries(&control.recorder, ENTRY_BUTTON, 0, 1), 1); /* the tap click, 50 ms after the lift */
    session_rig_init(&rig);
    step(&rig, 1000, INPUT_MODE_HANDHELD, true);
    step(&rig, 1100, INPUT_MODE_HANDHELD, false);
    frame.mouse_buttons = DESKTOP_MOUSE_LEFT;
    CHECK_EQ(input_session_update_desktop(&rig.session, &frame), DESKTOP_SOURCE_MOUSE);
    step(&rig, 1150, INPUT_MODE_HANDHELD, false);
    step(&rig, 1300, INPUT_MODE_HANDHELD, false);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_BUTTON, 0, 1), 1); /* only the mouse's own press */
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_BUTTON, 0, 0), 0);
}

static void releasing_the_desktop_lifts_every_held_button_and_key(void)
{
    struct session_rig rig;
    struct desktop_frame frame = desktop_frame_with_key(DESKTOP_USAGE_LEFT_SHIFT);
    session_rig_init(&rig);
    frame.mouse_buttons = DESKTOP_MOUSE_RIGHT;
    input_session_update_desktop(&rig.session, &frame);
    CHECK_EQ(input_session_release_desktop(&rig.session), DESKTOP_SOURCE_MOUSE | DESKTOP_SOURCE_KEYBOARD);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_BUTTON, 1, 0), 1);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_KEY, DESKTOP_VK_LEFT_SHIFT, 0), 1);
    CHECK_EQ(input_session_release_desktop(&rig.session), 0);
}

/* ---- desktop_feed ---- */

struct line_log {
    char lines[4][64];
    int count;
};

static struct line_log feed_lines;

static void collect_line(const char *line)
{
    if (feed_lines.count < 4)
        strncpy(feed_lines.lines[feed_lines.count], line, sizeof feed_lines.lines[0] - 1);
    ++feed_lines.count;
}

static void expect_line(int index, const char *text)
{
    CHECK(index < feed_lines.count && index < 4);
    if (index < feed_lines.count && index < 4)
        CHECK(strcmp(feed_lines.lines[index], text) == 0);
}

static struct hid_desktop_snapshot raw_read(uint64_t mouse_sampling, int mouse_dx, uint32_t mouse_buttons,
                                            unsigned key_usage)
{
    struct hid_desktop_snapshot snapshot;
    memset(&snapshot, 0, sizeof snapshot);
    snapshot.mouse_count = 1;
    snapshot.mouse[0] = (struct hid_raw_mouse){mouse_sampling, mouse_dx, 0, 0, mouse_buttons,
                                               HID_MOUSE_ATTRIBUTE_CONNECTED};
    snapshot.keyboard_present = true;
    if (key_usage != 0)
        snapshot.keyboard.keys[key_usage / 64] |= 1ull << (key_usage % 64);
    return snapshot;
}

static void the_first_event_of_each_device_is_logged_once(void)
{
    struct session_rig rig;
    struct desktop_feed feed;
    struct hid_desktop_snapshot snapshot;
    session_rig_init(&rig);
    memset(&feed, 0, sizeof feed);
    memset(&feed_lines, 0, sizeof feed_lines);
    snapshot = raw_read(100, 0, 0, 0); /* connected, idle: nothing to log */
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    snapshot = raw_read(100, 0, 0, DESKTOP_USAGE_A);
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    CHECK_EQ(feed_lines.count, 1);
    expect_line(0, DESKTOP_FEED_FIRST_KEYBOARD);
    CHECK_EQ(feed.last_sources, DESKTOP_SOURCE_KEYBOARD); /* the sources of the latest run, for the cursor policy */
    snapshot = raw_read(100, 0, 0, DESKTOP_USAGE_A);
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    snapshot = raw_read(101, 4, 0, 0); /* the key is lifted and the mouse moves */
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    CHECK_EQ(feed_lines.count, 2);
    expect_line(1, DESKTOP_FEED_FIRST_MOUSE);
    CHECK((feed.last_sources & DESKTOP_SOURCE_MOUSE) != 0);
    snapshot = raw_read(102, 7, 0, DESKTOP_USAGE_A);
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    CHECK_EQ(feed_lines.count, 2);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_MOVE, 4, 0), 1);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_MOVE, 7, 0), 1);
}

static void a_repeated_read_of_the_same_mouse_sample_moves_the_pointer_once(void)
{
    struct session_rig rig;
    struct desktop_feed feed;
    struct hid_desktop_snapshot snapshot = raw_read(100, 0, 0, 0);
    session_rig_init(&rig);
    memset(&feed, 0, sizeof feed);
    memset(&feed_lines, 0, sizeof feed_lines);
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    snapshot = raw_read(101, 9, 0, 0);
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_MOVE, 9, 0), 1);
    CHECK_EQ(feed_lines.count, 1);
}

static void both_devices_in_one_tick_log_the_mouse_then_the_keyboard(void)
{
    struct session_rig rig;
    struct desktop_feed feed;
    struct hid_desktop_snapshot snapshot = raw_read(100, 0, 0, 0);
    session_rig_init(&rig);
    memset(&feed, 0, sizeof feed);
    memset(&feed_lines, 0, sizeof feed_lines);
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    snapshot = raw_read(101, 0, DESKTOP_MOUSE_LEFT, DESKTOP_USAGE_D1);
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    CHECK_EQ(feed_lines.count, 2);
    expect_line(0, DESKTOP_FEED_FIRST_MOUSE);
    expect_line(1, DESKTOP_FEED_FIRST_KEYBOARD);
}

static void unplugging_the_mouse_lifts_its_button_and_logs_nothing_new(void)
{
    struct session_rig rig;
    struct desktop_feed feed;
    struct hid_desktop_snapshot snapshot = raw_read(100, 0, 0, 0);
    session_rig_init(&rig);
    memset(&feed, 0, sizeof feed);
    memset(&feed_lines, 0, sizeof feed_lines);
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    snapshot = raw_read(101, 0, DESKTOP_MOUSE_LEFT, 0);
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    snapshot.mouse_count = 0; /* the device is gone */
    desktop_feed_run(&feed, &snapshot, &rig.session, collect_line);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_BUTTON, 0, 1), 1);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_BUTTON, 0, 0), 1);
    CHECK_EQ(feed_lines.count, 1);
}

/* ---- the pad's own pointer ---- */

static void step_docked(struct session_rig *rig, uint64_t at, float stick_x)
{
    struct input_frame frame = touch_frame(at, INPUT_MODE_DOCKED, false);
    frame.left_stick.x = stick_x;
    CHECK_EQ(input_session_update(&rig->session, &frame), INPUT_FRAME_OK);
}

static void centred_sticks_do_not_warp_the_pointer_back_over_the_mouse(void)
{
    struct session_rig rig;
    struct desktop_frame frame = quiet_desktop_frame();
    session_rig_init(&rig);
    step_docked(&rig, 0, 0.0f);
    step_docked(&rig, 8, 0.0f);
    frame.mouse_dx = 30;
    frame.mouse_dy = 12;
    input_session_update_desktop(&rig.session, &frame);
    for (uint64_t at = 16; at < 200; at += 8)
        step_docked(&rig, at, 0.0f);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_MOVE, 30, 12), 1);
    for (int index = 0; index < rig.recorder.count; ++index)
        CHECK(rig.recorder.entries[index].kind != ENTRY_WARP);
}

/* Known interaction (see the report): a pad stick push warps to the pad's own stored pointer, not to
 * where the mouse left the cursor. This pins the behaviour so a change is noticed. */
static void a_stick_push_warps_to_the_pads_own_pointer(void)
{
    struct session_rig rig;
    struct desktop_frame frame = quiet_desktop_frame();
    int warps = 0;
    session_rig_init(&rig);
    step_docked(&rig, 0, 0.0f);
    frame.mouse_dx = 200;
    input_session_update_desktop(&rig.session, &frame);
    step_docked(&rig, 8, 1.0f);
    for (int index = 0; index < rig.recorder.count; ++index)
        warps += rig.recorder.entries[index].kind == ENTRY_WARP;
    CHECK(warps >= 1);
}

/* ---- desktop_feed_tick ---- */

static struct hid_desktop_snapshot fake_device;

static void fake_read(struct hid_desktop_snapshot *snapshot) { *snapshot = fake_device; }

static void a_tick_reads_through_the_given_reader(void)
{
    struct session_rig rig;
    struct desktop_feed feed;
    session_rig_init(&rig);
    memset(&feed, 0, sizeof feed);
    memset(&feed_lines, 0, sizeof feed_lines);
    fake_device = raw_read(100, 0, 0, 0);
    desktop_feed_tick(&feed, fake_read, &rig.session, collect_line);
    fake_device = raw_read(101, 6, 0, DESKTOP_USAGE_D0);
    desktop_feed_tick(&feed, fake_read, &rig.session, collect_line);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_MOVE, 6, 0), 1);
    CHECK_EQ(count_entries(&rig.recorder, ENTRY_KEY, '0', 1), 1);
    CHECK_EQ(feed_lines.count, 2);
    expect_line(0, DESKTOP_FEED_FIRST_MOUSE);
    expect_line(1, DESKTOP_FEED_FIRST_KEYBOARD);
}

int main(void)
{
    relative_moves_announce_pointer_intent_only_when_they_move();
    button_presses_announce_intent_for_indices_0_to_7_only();
    wheel_announces_intent_only_when_it_turns();
    keys_outside_1_to_255_never_reach_the_runtime();
    a_mouse_press_first_releases_a_held_finger_button();
    a_pending_click_or_a_stream_counts_as_owning_the_cursor();
    a_mouse_release_or_an_idle_recogniser_leaves_the_finger_alone();
    a_bridge_without_a_recogniser_still_forwards_the_press();
    desktop_events_flow_in_handheld_and_docked_mode();
    a_mouse_press_cancels_the_click_a_finger_tap_had_scheduled();
    releasing_the_desktop_lifts_every_held_button_and_key();
    the_first_event_of_each_device_is_logged_once();
    a_repeated_read_of_the_same_mouse_sample_moves_the_pointer_once();
    both_devices_in_one_tick_log_the_mouse_then_the_keyboard();
    unplugging_the_mouse_lifts_its_button_and_logs_nothing_new();
    centred_sticks_do_not_warp_the_pointer_back_over_the_mouse();
    a_stick_push_warps_to_the_pads_own_pointer();
    a_tick_reads_through_the_given_reader();
    return check_finish("desktop_session");
}
