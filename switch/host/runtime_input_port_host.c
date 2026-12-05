/* Binds runtime_input_port to the real game runtime (android/host void_input_* and s2_touch_*).
 * Each function mirrors the Java_org_sims2_port_GameActivity_native* call it replaces in
 * android/host/android_main.c. Linked only into the full game NRO; the app-layer probe uses a
 * counting fake instead. Compile-checked under devkitA64; not run (the runtime does not execute
 * the game yet). */
#include <string.h>
#include <stdatomic.h>

#include "input.h"
#include "runtime_input_port.h"
#include "sims2_settings.h"

static _Atomic unsigned touch_event_count;

static void count_touch_event(void) { atomic_fetch_add(&touch_event_count, 1); }
unsigned runtime_input_touch_event_count(void) { return atomic_load(&touch_event_count); }

static void bound_screen_size(void *user, int *width, int *height) { (void)user; void_input_screen_size(width, height); }
static void bound_cursor(void *user, uint32_t *x, uint32_t *y) { (void)user; void_input_cursor(x, y); }
static void bound_intent(void *user) { (void)user; count_touch_event(); s2_touch_camera_pointer_intent(); }
static void bound_move(void *user, int dx, int dy) { (void)user; void_input_mouse_move(dx, dy); }
static void bound_warp(void *user, int x, int y) { (void)user; void_input_mouse_warp(x, y); }
static void bound_button(void *user, int button, bool down) { (void)user; void_input_mouse_button(button, down); }
static void bound_wheel(void *user, int delta) { (void)user; void_input_mouse_wheel(delta); }
static void bound_key(void *user, uint32_t vk, bool down) { (void)user; void_input_key(vk, down); }
static void bound_contact(void *user, bool active) { (void)user; count_touch_event(); s2_touch_camera_contact(active); }
static void bound_stop_fling(void *user) { (void)user; count_touch_event(); s2_touch_cancel_fling(); }

static bool bound_camera(void *user, float dx, float dy, float radians, float zoom, float pitch)
{
    (void)user;
    count_touch_event();
    return s2_touch_camera(dx, dy, radians, zoom, pitch) != 0;
}

static bool bound_pan(void *user, float from_x, float from_y, float to_x, float to_y)
{
    (void)user;
    count_touch_event();
    return s2_touch_pan(from_x, from_y, to_x, to_y) != 0;
}

static bool bound_pan_cas(void *user, float dy)
{
    uint32_t value;
    (void)user;
    memcpy(&value, &dy, sizeof value);
    count_touch_event();
    return s2_touch_ui_command(S2_UI_CAS_PAN, value) != 0;
}

static bool bound_scroll(void *user, int x, int y, int amount, unsigned context, uint64_t size, unsigned epoch)
{
    (void)user;
    count_touch_event();
    return s2_touch_scroll(x, y, amount, context, size, epoch) != 0;
}

static bool bound_fling(void *user, int x, int y, int amount, unsigned context, uint64_t size, unsigned epoch,
                        uint64_t owner)
{
    (void)user;
    count_touch_event();
    return s2_touch_fling(x, y, amount, context, size, epoch, owner) != 0;
}

static bool bound_catalog(void *user, int x, int y, unsigned context, uint64_t size, unsigned epoch)
{
    (void)user;
    count_touch_event();
    return s2_touch_catalog_info(x, y, context, size, epoch) != 0;
}

static bool bound_clear_catalog(void *user)
{
    (void)user;
    count_touch_event();
    return s2_touch_ui_command(S2_UI_CLEAR_CATALOG, 0) != 0;
}

struct runtime_input_port runtime_input_port_host(void)
{
    struct runtime_input_port port = {NULL, bound_screen_size, bound_cursor, bound_intent, bound_move, bound_warp,
                                      bound_button, bound_wheel, bound_key, bound_contact, bound_camera, bound_pan,
                                      bound_pan_cas, bound_scroll, bound_fling, bound_stop_fling, bound_catalog,
                                      bound_clear_catalog};
    return port;
}
