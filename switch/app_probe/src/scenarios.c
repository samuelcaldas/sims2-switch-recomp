/* Scripted chains of the Java-port layers. See scenarios.h. */
#include "scenarios.h"

#include <string.h>

#include "input_bridge.h"

#define VIEW_WIDTH 1280.0f
#define VIEW_HEIGHT 720.0f
#define FRAME_MS 16u
#define TAP_START_MS 1000u /* the recogniser treats time 0 as an unarmed timer, so start later */

static struct scenario_counts *tally(void *user) { return user; }
static void port_screen(void *user, int *width, int *height) { (void)user; *width = 1280; *height = 720; }
static void port_cursor(void *user, uint32_t *x, uint32_t *y) { (void)user; *x = 640; *y = 360; }
static void port_intent(void *user) { (void)user; }
static void port_move(void *user, int dx, int dy) { (void)dx; (void)dy; ++tally(user)->mouse_moves; }
static void port_warp(void *user, int x, int y) { (void)x; (void)y; ++tally(user)->mouse_warps; }
static void port_wheel(void *user, int delta) { (void)user; (void)delta; }
static void port_contact(void *user, bool active) { (void)user; (void)active; }
static void port_stop_fling(void *user) { (void)user; }

static void port_button(void *user, int button, bool down)
{
    (void)button;
    if (down)
        ++tally(user)->mouse_buttons_down;
    else
        ++tally(user)->mouse_buttons_up;
}

static void port_key(void *user, uint32_t vk, bool down) { (void)vk; (void)down; ++tally(user)->keys; }

static bool port_camera(void *user, float dx, float dy, float radians, float zoom, float pitch)
{
    (void)dx; (void)dy; (void)radians; (void)zoom; (void)pitch;
    ++tally(user)->cameras;
    return true;
}

static bool port_pan(void *user, float a, float b, float c, float d) { (void)user; (void)a; (void)b; (void)c; (void)d; return true; }
static bool port_pan_cas(void *user, float dy) { (void)user; (void)dy; return true; }

static bool port_scroll(void *user, int x, int y, int amount, unsigned context, uint64_t size, unsigned epoch)
{
    (void)x; (void)y; (void)amount; (void)context; (void)size; (void)epoch;
    ++tally(user)->scrolls;
    return true;
}

static bool port_fling(void *user, int x, int y, int amount, unsigned context, uint64_t size, unsigned epoch,
                       uint64_t owner)
{
    (void)user; (void)x; (void)y; (void)amount; (void)context; (void)size; (void)epoch; (void)owner;
    return true;
}

static bool port_catalog(void *user, int x, int y, unsigned context, uint64_t size, unsigned epoch)
{
    (void)user; (void)x; (void)y; (void)context; (void)size; (void)epoch;
    return true;
}

static bool port_clear_catalog(void *user) { (void)user; return true; }

static uint32_t world_context(void *user) { (void)user; return TOUCH_CONTEXT_TOWN; }
static uint64_t world_value(void *user) { (void)user; return 0; }
static uint64_t world_epoch(void *user) { (void)user; return 1; }
static uint64_t world_game_size(void *user) { (void)user; return (uint64_t)720 << 32 | 1280u; }
static bool world_rewards(void *user) { (void)user; return false; }
static uint32_t world_hit_kind(void *user, float x, float y) { (void)user; (void)x; (void)y; return TOUCH_KIND_UI; }

static bool world_ui_pick(void *user, float x, float y, float diameter, struct touch_pick *out)
{
    (void)user; (void)diameter;
    *out = (struct touch_pick){TOUCH_KIND_UI, x, y};
    return true;
}

static int world_targets(void *user, float x, float y, int radius, struct touch_world_target *out, int max)
{
    (void)user; (void)x; (void)y; (void)radius; (void)out; (void)max;
    return 0;
}

static bool world_confirm(void *user, int x, int y, int64_t key) { (void)user; (void)x; (void)y; (void)key; return false; }

struct chain {
    struct scenario_counts *counts;
    struct input_bridge bridge;
    struct touch_recognizer recognizer;
    struct pad_mapper mapper;
};

static void chain_init(struct chain *chain, struct scenario_counts *counts)
{
    struct runtime_input_port port = {counts, port_screen, port_cursor, port_intent, port_move, port_warp,
                                      port_button, port_wheel, port_key, port_contact, port_camera, port_pan,
                                      port_pan_cas, port_scroll, port_fling, port_stop_fling, port_catalog,
                                      port_clear_catalog};
    struct touch_world world = {NULL, world_context, world_value, world_game_size, world_epoch, world_value,
                                world_rewards, world_hit_kind, world_ui_pick, world_targets, world_confirm};
    struct touch_config config;
    memset(counts, 0, sizeof *counts);
    chain->counts = counts;
    input_bridge_init(&chain->bridge, &port, NULL, VIEW_WIDTH, VIEW_HEIGHT);
    touch_config_default(&config, 1280, 720);
    touch_recognizer_init(&chain->recognizer, &config, &world, input_bridge_touch_sink(&chain->bridge));
    pad_mapper_init(&chain->mapper, input_bridge_pad_sink(&chain->bridge));
    input_bridge_attach_recognizer(&chain->bridge, &chain->recognizer);
}

static void feed(struct chain *chain, const struct input_frame *frame)
{
    touch_recognizer_update(&chain->recognizer, frame);
    pad_mapper_update(&chain->mapper, frame);
}

int scenario_touch_tap(struct scenario_counts *counts)
{
    struct chain chain;
    struct input_frame frame;
    chain_init(&chain, counts);
    input_frame_clear(&frame, TAP_START_MS);
    input_frame_add_touch(&frame, 1, 640.0f, 360.0f);
    feed(&chain, &frame);
    input_frame_clear(&frame, TAP_START_MS + 100);
    feed(&chain, &frame);
    touch_recognizer_tick(&chain.recognizer, TAP_START_MS + 1000);
    return counts->mouse_buttons_down == 1 && counts->mouse_buttons_up == 1 ? 0 : 1;
}

int scenario_docked_pointer(struct scenario_counts *counts)
{
    struct chain chain;
    struct input_frame frame;
    chain_init(&chain, counts);
    for (uint64_t time = 0; time <= 1000; time += FRAME_MS) {
        input_frame_clear(&frame, time);
        frame.mode = INPUT_MODE_DOCKED;
        frame.left_stick.x = 1.0f;
        feed(&chain, &frame);
    }
    return counts->mouse_warps > 0 && counts->mouse_buttons_down == 0 ? 0 : 1;
}

int scenario_pad_camera(struct scenario_counts *counts)
{
    struct chain chain;
    struct input_frame frame;
    chain_init(&chain, counts);
    for (uint64_t time = 0; time <= 500; time += FRAME_MS) {
        input_frame_clear(&frame, time);
        frame.right_stick.y = 1.0f;
        feed(&chain, &frame);
    }
    return counts->cameras > 0 ? 0 : 1;
}

static uint32_t mix(uint32_t hash, uint32_t value)
{
    return (hash ^ value) * 16777619u;
}

static uint32_t mix_counts(uint32_t hash, const struct scenario_counts *counts)
{
    hash = mix(hash, counts->mouse_moves);
    hash = mix(hash, counts->mouse_warps);
    hash = mix(hash, counts->mouse_buttons_down);
    hash = mix(hash, counts->mouse_buttons_up);
    hash = mix(hash, counts->keys);
    hash = mix(hash, counts->cameras);
    return mix(hash, counts->scrolls);
}

uint32_t scenario_checksum(const struct scenario_counts *tap, const struct scenario_counts *docked,
                           const struct scenario_counts *camera)
{
    return mix_counts(mix_counts(mix_counts(2166136261u, tap), docked), camera);
}
