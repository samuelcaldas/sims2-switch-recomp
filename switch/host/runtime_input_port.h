/* runtime_input_port: the calls the input bridge makes into the game runtime.
 *
 * Purpose: input_bridge translates recogniser and pad events into these calls, the same calls the
 * Android JNI layer (android/host/android_main.c) makes into void_input_* and s2_touch_*. A table of
 * function pointers keeps the bridge host-testable with a fake; runtime_input_port_host.c binds the
 * real runtime. Boolean results mean "the runtime accepted the event" exactly as the JNI booleans.
 */
#ifndef SWITCH_HOST_RUNTIME_INPUT_PORT_H
#define SWITCH_HOST_RUNTIME_INPUT_PORT_H

#include <stdbool.h>
#include <stdint.h>

struct runtime_input_port {
    void *user;
    void (*screen_size)(void *user, int *width, int *height);
    void (*cursor)(void *user, uint32_t *x, uint32_t *y);
    void (*pointer_intent)(void *user);
    void (*mouse_move)(void *user, int dx, int dy);
    void (*mouse_warp)(void *user, int x, int y);
    void (*mouse_button)(void *user, int button, bool down);
    void (*mouse_wheel)(void *user, int delta);
    void (*key)(void *user, uint32_t vk, bool down);
    void (*camera_contact)(void *user, bool active);
    bool (*camera)(void *user, float dx, float dy, float radians, float zoom, float pitch);
    bool (*pan)(void *user, float from_x, float from_y, float to_x, float to_y);
    bool (*pan_cas)(void *user, float dy);
    bool (*scroll)(void *user, int x, int y, int amount, unsigned context, uint64_t size, unsigned epoch);
    bool (*fling)(void *user, int x, int y, int amount, unsigned context, uint64_t size, unsigned epoch,
                  uint64_t owner);
    void (*stop_fling)(void *user);
    bool (*catalog_info)(void *user, int x, int y, unsigned context, uint64_t size, unsigned epoch);
    bool (*clear_catalog)(void *user);
};

/* The real runtime (runtime_input_port_host.c); user is unused. */
struct runtime_input_port runtime_input_port_host(void);
unsigned runtime_input_touch_event_count(void);

#endif
