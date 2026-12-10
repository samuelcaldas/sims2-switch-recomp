/* Touch and pad events to the game runtime. See input_bridge.h. */
#include "input_bridge.h"

#include <math.h>
#include <stddef.h>

static void refresh_fit(struct input_bridge *bridge)
{
    bridge->port.screen_size(bridge->port.user, &bridge->fit.game_width, &bridge->fit.game_height);
}

/* Game pixels for a view point; false (and nothing else) for non-finite or unusable input. */
static bool locate(struct input_bridge *bridge, float x, float y, int *game_x, int *game_y)
{
    refresh_fit(bridge);
    view_fit_to_game(&bridge->fit, x, y, game_x, game_y);
    return *game_x >= 0 && *game_y >= 0;
}

static bool locate_inside(struct input_bridge *bridge, float x, float y, int *game_x, int *game_y)
{
    refresh_fit(bridge);
    return view_fit_to_game(&bridge->fit, x, y, game_x, game_y);
}

static void move_absolute(struct input_bridge *bridge, const struct touch_event *event)
{
    int target_x, target_y;
    uint32_t cursor_x, cursor_y;
    if (!locate(bridge, event->x, event->y, &target_x, &target_y))
        return;
    bridge->port.pointer_intent(bridge->port.user);
    bridge->port.cursor(bridge->port.user, &cursor_x, &cursor_y);
    bridge->port.mouse_move(bridge->port.user, target_x - (int)cursor_x, target_y - (int)cursor_y);
}

static void warp_to(struct input_bridge *bridge, float x, float y)
{
    int target_x, target_y;
    if (!locate(bridge, x, y, &target_x, &target_y))
        return;
    bridge->port.pointer_intent(bridge->port.user);
    bridge->port.mouse_warp(bridge->port.user, target_x, target_y);
}

static void press_button(struct input_bridge *bridge, const struct touch_event *event)
{
    if (event->down && event->button <= INPUT_BRIDGE_MAX_MOUSE_BUTTON)
        bridge->port.pointer_intent(bridge->port.user);
    bridge->port.mouse_button(bridge->port.user, (int)event->button, event->down);
}

static void turn_wheel(struct input_bridge *bridge, const struct touch_event *event)
{
    if (event->amount != 0)
        bridge->port.pointer_intent(bridge->port.user);
    bridge->port.mouse_wheel(bridge->port.user, event->amount);
}

static void press_key(struct input_bridge *bridge, const struct touch_event *event)
{
    if (event->vk > 0 && event->vk <= INPUT_BRIDGE_MAX_VIRTUAL_KEY)
        bridge->port.key(bridge->port.user, event->vk, event->down);
}

/* Epochs above 32 bits cannot be passed to the runtime; the Java returned false for them. */
static bool epoch_fits(uint64_t epoch)
{
    return epoch <= UINT32_MAX;
}

static bool scroll_at(struct input_bridge *bridge, const struct touch_event *event)
{
    int game_x, game_y;
    if (!epoch_fits(event->epoch) || !locate_inside(bridge, event->x, event->y, &game_x, &game_y))
        return false;
    return bridge->port.scroll(bridge->port.user, game_x, game_y, event->amount, event->context, event->size,
                               (unsigned)event->epoch);
}

static bool fling_at(struct input_bridge *bridge, const struct touch_event *event)
{
    int game_x, game_y;
    if (!epoch_fits(event->epoch) || !locate_inside(bridge, event->x, event->y, &game_x, &game_y))
        return false;
    return bridge->port.fling(bridge->port.user, game_x, game_y, event->amount, event->context, event->size,
                              (unsigned)event->epoch, event->owner);
}

static bool catalog_at(struct input_bridge *bridge, const struct touch_event *event)
{
    int game_x, game_y;
    if (!epoch_fits(event->epoch) || !locate_inside(bridge, event->x, event->y, &game_x, &game_y))
        return false;
    return bridge->port.catalog_info(bridge->port.user, game_x, game_y, event->context, event->size,
                                     (unsigned)event->epoch);
}

static bool route_world(struct input_bridge *bridge, const struct touch_event *event)
{
    const struct runtime_input_port *port = &bridge->port;
    switch (event->kind) {
    case TOUCH_EVENT_CAMERA:
        return port->camera(port->user, event->dx, event->dy, event->radians, event->zoom, event->pitch);
    case TOUCH_EVENT_PAN:
        return port->pan(port->user, event->x, event->y, event->to_x, event->to_y);
    case TOUCH_EVENT_PAN_CAS:
        return port->pan_cas(port->user, event->y);
    case TOUCH_EVENT_SCROLL:
        return scroll_at(bridge, event);
    case TOUCH_EVENT_FLING:
        return fling_at(bridge, event);
    case TOUCH_EVENT_CATALOG_INFO:
        return catalog_at(bridge, event);
    case TOUCH_EVENT_CLEAR_CATALOG:
        return port->clear_catalog(port->user);
    default:
        return true;
    }
}

static void route_ui(struct input_bridge *bridge, const struct touch_event *event)
{
    const struct bridge_ui *ui = &bridge->ui;
    if (event->kind == TOUCH_EVENT_CHEATS_REQUESTED && ui->cheats_requested)
        ui->cheats_requested(ui->user);
    else if (event->kind == TOUCH_EVENT_CHEAT_MENU_HINT && ui->cheat_menu_hint)
        ui->cheat_menu_hint(ui->user);
    else if (event->kind == TOUCH_EVENT_TEXT_REQUESTED && ui->text_requested)
        ui->text_requested(ui->user, event->x, event->y);
    else if (event->kind == TOUCH_EVENT_NOTICE && ui->notice)
        ui->notice(ui->user, event->notice);
    else if (event->kind == TOUCH_EVENT_TARGET_CHOOSER && ui->target_chooser)
        ui->target_chooser(ui->user, event->count);
}

static bool route_pointer(struct input_bridge *bridge, const struct touch_event *event)
{
    switch (event->kind) {
    case TOUCH_EVENT_MOUSE_MOVE: move_absolute(bridge, event); return true;
    case TOUCH_EVENT_MOUSE_WARP: warp_to(bridge, event->x, event->y); return true;
    case TOUCH_EVENT_MOUSE_BUTTON: press_button(bridge, event); return true;
    case TOUCH_EVENT_MOUSE_WHEEL: turn_wheel(bridge, event); return true;
    case TOUCH_EVENT_KEY: press_key(bridge, event); return true;
    case TOUCH_EVENT_CAMERA_CONTACT: bridge->port.camera_contact(bridge->port.user, event->down); return true;
    case TOUCH_EVENT_STOP_FLING: bridge->port.stop_fling(bridge->port.user); return true;
    default: return false;
    }
}

static bool touch_emit(void *user, const struct touch_event *event)
{
    struct input_bridge *bridge = user;
    if (route_pointer(bridge, event))
        return true;
    route_ui(bridge, event);
    return route_world(bridge, event);
}

/* The buttons that act on the game by its context: Options, floors, speed, camera centring. False for any other event. */
static bool pad_button(struct touch_recognizer *recognizer, const struct pad_event *event)
{
    switch (event->kind) {
    case PAD_EVENT_OPTIONS: touch_recognizer_controller_options(recognizer); return true;
    case PAD_EVENT_FLOOR: touch_recognizer_controller_floor(recognizer, event->amount); return true;
    case PAD_EVENT_SPEED: touch_recognizer_controller_speed(recognizer); return true;
    case PAD_EVENT_CENTER: touch_recognizer_controller_center(recognizer); return true;
    default: return false;
    }
}

static void pad_controller(struct input_bridge *bridge, const struct pad_event *event)
{
    struct touch_recognizer *recognizer = bridge->recognizer;
    if (!recognizer || pad_button(recognizer, event))
        return;
    switch (event->kind) {
    case PAD_EVENT_CLICK: touch_recognizer_controller_click(recognizer, event->x, event->y, event->right); break;
    case PAD_EVENT_KEY: touch_recognizer_controller_key(recognizer, event->vk); break;
    case PAD_EVENT_SCROLL: touch_recognizer_controller_scroll(recognizer, event->x, event->y, event->amount); break;
    case PAD_EVENT_DPAD_PAN: touch_recognizer_controller_pan(recognizer, event->x, event->y, event->dx, event->dy); break;
    case PAD_EVENT_BACK: touch_recognizer_back(recognizer); break;
    default: break;
    }
}

static void pad_emit(void *user, const struct pad_event *event)
{
    struct input_bridge *bridge = user;
    if (event->kind == PAD_EVENT_POINTER_WARP)
        warp_to(bridge, event->x, event->y);
    else if (event->kind == PAD_EVENT_CAMERA)
        bridge->port.camera(bridge->port.user, event->dx, event->dy, event->radians, event->zoom, event->pitch);
    else
        pad_controller(bridge, event);
}

void input_bridge_init(struct input_bridge *bridge, const struct runtime_input_port *port,
                       const struct bridge_ui *ui, float view_width, float view_height)
{
    bridge->port = *port;
    bridge->ui = ui ? *ui : (struct bridge_ui){0};
    bridge->fit = (struct view_fit){0, 0, view_width, view_height};
    bridge->recognizer = NULL;
}

void input_bridge_attach_recognizer(struct input_bridge *bridge, struct touch_recognizer *recognizer)
{
    bridge->recognizer = recognizer;
}

struct touch_event_sink input_bridge_touch_sink(struct input_bridge *bridge)
{
    struct touch_event_sink sink = {bridge, touch_emit};
    return sink;
}

struct pad_sink input_bridge_pad_sink(struct input_bridge *bridge)
{
    struct pad_sink sink = {bridge, pad_emit};
    return sink;
}
