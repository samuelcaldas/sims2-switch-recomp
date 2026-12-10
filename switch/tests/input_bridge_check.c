/* Host check for input_bridge: every touch/pad event reaches the runtime port with the Android JNI
 * guards, view-normalised points become game pixels, UI events reach the callbacks. */
#include <math.h>
#include <string.h>

#include "check_support.h"
#include "input_bridge.h"

struct recorder {
    int width, height;
    uint32_t cursor_x, cursor_y;
    int intents, moves, warps, buttons, wheels, keys, contacts, cameras, pans, cas, scrolls, flings, stops, catalogs, clears;
    int last_dx, last_dy, last_x, last_y, last_button, last_wheel, last_amount;
    uint32_t last_vk;
    bool last_down, accept;
    uint64_t last_size, last_owner;
    unsigned last_epoch;
};

static struct recorder *rec(void *user) { return user; }
static void screen_size(void *u, int *w, int *h) { *w = rec(u)->width; *h = rec(u)->height; }
static void cursor(void *u, uint32_t *x, uint32_t *y) { *x = rec(u)->cursor_x; *y = rec(u)->cursor_y; }
static void intent(void *u) { ++rec(u)->intents; }
static void move(void *u, int dx, int dy) { ++rec(u)->moves; rec(u)->last_dx = dx; rec(u)->last_dy = dy; }
static void warp(void *u, int x, int y) { ++rec(u)->warps; rec(u)->last_x = x; rec(u)->last_y = y; }
static void button(void *u, int b, bool d) { ++rec(u)->buttons; rec(u)->last_button = b; rec(u)->last_down = d; }
static void wheel(void *u, int d) { ++rec(u)->wheels; rec(u)->last_wheel = d; }
static void key(void *u, uint32_t vk, bool d) { ++rec(u)->keys; rec(u)->last_vk = vk; rec(u)->last_down = d; }
static void contact(void *u, bool a) { ++rec(u)->contacts; rec(u)->last_down = a; }
static bool camera(void *u, float a, float b, float c, float d, float e)
{ (void)a; (void)b; (void)c; (void)d; (void)e; ++rec(u)->cameras; return rec(u)->accept; }
static bool pan(void *u, float a, float b, float c, float d)
{ (void)a; (void)b; (void)c; (void)d; ++rec(u)->pans; return rec(u)->accept; }
static bool pan_cas(void *u, float dy) { (void)dy; ++rec(u)->cas; return rec(u)->accept; }
static bool scroll(void *u, int x, int y, int amount, unsigned ctx, uint64_t size, unsigned epoch)
{
    (void)ctx;
    ++rec(u)->scrolls; rec(u)->last_x = x; rec(u)->last_y = y; rec(u)->last_amount = amount;
    rec(u)->last_size = size; rec(u)->last_epoch = epoch;
    return rec(u)->accept;
}
static bool fling(void *u, int x, int y, int amount, unsigned ctx, uint64_t size, unsigned epoch, uint64_t owner)
{
    (void)x; (void)y; (void)amount; (void)ctx; (void)size; (void)epoch;
    ++rec(u)->flings; rec(u)->last_owner = owner;
    return rec(u)->accept;
}
static void stop_fling(void *u) { ++rec(u)->stops; }
static bool catalog(void *u, int x, int y, unsigned c, uint64_t s, unsigned e)
{ (void)x; (void)y; (void)c; (void)s; (void)e; ++rec(u)->catalogs; return rec(u)->accept; }
static bool clear_catalog(void *u) { ++rec(u)->clears; return rec(u)->accept; }

struct ui_log { int cheats, hint, text, notice, chooser; uint32_t count; enum touch_notice last; };
static void ui_cheats(void *u) { ++((struct ui_log *)u)->cheats; }
static void ui_hint(void *u) { ++((struct ui_log *)u)->hint; }
static void ui_text(void *u, float x, float y) { (void)x; (void)y; ++((struct ui_log *)u)->text; }
static void ui_notice(void *u, enum touch_notice n) { ((struct ui_log *)u)->last = n; ++((struct ui_log *)u)->notice; }
static void ui_chooser(void *u, uint32_t c) { ((struct ui_log *)u)->count = c; ++((struct ui_log *)u)->chooser; }

struct rig {
    struct recorder recorder;
    struct ui_log ui;
    struct input_bridge bridge;
};

static void rig_init(struct rig *rig)
{
    struct runtime_input_port port = {&rig->recorder, screen_size, cursor, intent, move, warp, button, wheel,
                                      key, contact, camera, pan, pan_cas, scroll, fling, stop_fling, catalog,
                                      clear_catalog};
    struct bridge_ui ui = {&rig->ui, ui_cheats, ui_hint, ui_text, ui_notice, ui_chooser};
    memset(rig, 0, sizeof *rig);
    rig->recorder.width = 1280; rig->recorder.height = 720; rig->recorder.accept = true;
    port.user = &rig->recorder;
    ui.user = &rig->ui;
    input_bridge_init(&rig->bridge, &port, &ui, 1280.0f, 720.0f);
}

static bool emit(struct rig *rig, struct touch_event event)
{
    struct touch_event_sink sink = input_bridge_touch_sink(&rig->bridge);
    return sink.emit(sink.user, &event);
}

static void check_absolute_move_is_relative_to_cursor(void)
{
    struct rig rig;
    rig_init(&rig);
    rig.recorder.cursor_x = 600; rig.recorder.cursor_y = 300;
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_MOUSE_MOVE, .x = 0.5f, .y = 0.5f});
    CHECK_EQ(rig.recorder.intents, 1);
    CHECK_EQ(rig.recorder.moves, 1);
    CHECK_EQ(rig.recorder.last_dx, 40);
    CHECK_EQ(rig.recorder.last_dy, 60);
}

static void check_warp_button_wheel_key(void)
{
    struct rig rig;
    rig_init(&rig);
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_MOUSE_WARP, .x = 0.25f, .y = 0.5f});
    CHECK_EQ(rig.recorder.warps, 1);
    CHECK_EQ(rig.recorder.last_x, 320);
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_MOUSE_BUTTON, .button = 3, .down = true});
    CHECK_EQ(rig.recorder.buttons, 1);
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_MOUSE_BUTTON, .button = 9, .down = true});
    CHECK_EQ(rig.recorder.buttons, 2); /* Android still forwards, but without the intent call */
    CHECK_EQ(rig.recorder.intents, 2);
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_MOUSE_WHEEL, .amount = 120});
    CHECK_EQ(rig.recorder.last_wheel, 120);
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_MOUSE_WHEEL, .amount = 0});
    CHECK_EQ(rig.recorder.intents, 3);
}

static void check_key_range_filter(void)
{
    struct rig rig;
    rig_init(&rig);
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_KEY, .vk = 0, .down = true});
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_KEY, .vk = 256, .down = true});
    CHECK_EQ(rig.recorder.keys, 0);
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_KEY, .vk = 255, .down = true});
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_KEY, .vk = 1, .down = false});
    CHECK_EQ(rig.recorder.keys, 2);
    CHECK_EQ(rig.recorder.last_vk, 1);
}

static void check_scroll_guards(void)
{
    struct rig rig;
    bool accepted;
    rig_init(&rig);
    accepted = emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_SCROLL, .x = 0.5f, .y = 0.5f, .amount = -3,
                                               .context = 2, .size = 77, .epoch = 5});
    CHECK(accepted);
    CHECK_EQ(rig.recorder.last_x, 640);
    CHECK_EQ(rig.recorder.last_amount, -3);
    CHECK_EQ(rig.recorder.last_size, 77);
    accepted = emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_SCROLL, .x = 0.5f, .y = 0.5f,
                                               .epoch = (uint64_t)UINT32_MAX + 1});
    CHECK(!accepted);
    accepted = emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_SCROLL, .x = NAN, .y = 0.5f});
    CHECK(!accepted);
    CHECK_EQ(rig.recorder.scrolls, 1);
    rig.recorder.accept = false;
    accepted = emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_FLING, .x = 0.5f, .y = 0.5f, .owner = 9});
    CHECK(!accepted);
    CHECK_EQ(rig.recorder.last_owner, 9);
}

static void check_camera_pan_and_catalog_route_results(void)
{
    struct rig rig;
    rig_init(&rig);
    CHECK(emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_CAMERA, .dx = 1.0f}));
    CHECK(emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_PAN, .x = 0.1f, .to_x = 0.2f}));
    CHECK(emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_PAN_CAS, .y = 4.0f}));
    CHECK(emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_CATALOG_INFO, .x = 0.5f, .y = 0.5f}));
    CHECK(emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_CLEAR_CATALOG}));
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_CAMERA_CONTACT, .down = true});
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_STOP_FLING});
    CHECK_EQ(rig.recorder.cameras + rig.recorder.pans + rig.recorder.cas + rig.recorder.catalogs +
                 rig.recorder.clears + rig.recorder.contacts + rig.recorder.stops, 7);
}

static void check_ui_events_reach_callbacks(void)
{
    struct rig rig;
    rig_init(&rig);
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_CHEATS_REQUESTED});
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_CHEAT_MENU_HINT});
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_TEXT_REQUESTED, .x = 0.3f, .y = 0.4f});
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_NOTICE, .notice = TOUCH_NOTICE_CHOOSE_TOOL});
    emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_TARGET_CHOOSER, .count = 4});
    CHECK_EQ(rig.ui.cheats + rig.ui.hint + rig.ui.text + rig.ui.notice + rig.ui.chooser, 5);
    CHECK_EQ(rig.ui.count, 4);
    CHECK_EQ(rig.ui.last, TOUCH_NOTICE_CHOOSE_TOOL);
}

static void check_null_ui_drops_events_safely(void)
{
    struct rig rig;
    struct runtime_input_port port;
    rig_init(&rig);
    port = rig.bridge.port;
    input_bridge_init(&rig.bridge, &port, NULL, 1280.0f, 720.0f);
    CHECK(emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_CHEATS_REQUESTED}));
    CHECK(emit(&rig, (struct touch_event){.kind = TOUCH_EVENT_TARGET_CHOOSER, .count = 1}));
}

static void check_pad_events(void)
{
    struct rig rig;
    struct pad_sink sink;
    struct pad_event event;
    rig_init(&rig);
    sink = input_bridge_pad_sink(&rig.bridge);
    memset(&event, 0, sizeof event);
    event.kind = PAD_EVENT_POINTER_WARP; event.x = 0.5f; event.y = 0.5f;
    sink.emit(sink.user, &event);
    CHECK_EQ(rig.recorder.warps, 1);
    event.kind = PAD_EVENT_CAMERA; event.dx = 1.0f;
    sink.emit(sink.user, &event);
    CHECK_EQ(rig.recorder.cameras, 1);
    event.kind = PAD_EVENT_CLICK; /* no recogniser attached: dropped without crashing */
    sink.emit(sink.user, &event);
    event.kind = PAD_EVENT_BACK;
    sink.emit(sink.user, &event);
    event.kind = PAD_EVENT_DPAD_PAN; event.dx = 0.01f; event.dy = 0.02f; /* likewise: it needs the recogniser */
    sink.emit(sink.user, &event);
    event.kind = PAD_EVENT_OPTIONS; /* Plus and the shoulders also need it: dropped without a crash, no UI callback */
    sink.emit(sink.user, &event);
    event.kind = PAD_EVENT_FLOOR; event.amount = 1;
    sink.emit(sink.user, &event);
    event.amount = -1;
    sink.emit(sink.user, &event);
    event.kind = PAD_EVENT_SPEED; /* Y and R3 need the recogniser as well: dropped without a crash, no UI callback */
    sink.emit(sink.user, &event);
    event.kind = PAD_EVENT_CENTER;
    sink.emit(sink.user, &event);
    CHECK_EQ(rig.ui.cheats + rig.ui.hint + rig.ui.text + rig.ui.notice + rig.ui.chooser, 0);
    CHECK_EQ(rig.recorder.cameras, 1);
}

int main(void)
{
    check_absolute_move_is_relative_to_cursor();
    check_warp_button_wheel_key();
    check_key_range_filter();
    check_scroll_guards();
    check_camera_pan_and_catalog_route_results();
    check_ui_events_reach_callbacks();
    check_null_ui_drops_events_safely();
    check_pad_events();
    return check_finish("input_bridge");
}
