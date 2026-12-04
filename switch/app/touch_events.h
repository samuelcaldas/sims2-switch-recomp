/* touch_event: the logical events the recogniser emits, one per Java JNI call or UI callback
 * (mapping table in docs/sot/switch-java-port-map.md). The sink returns whether the receiver
 * accepted the event; only SCROLL and FLING results are used (the Java used the JNI boolean to
 * decide whether to consume scroll distance). Other events: return true. */
#ifndef SWITCH_APP_TOUCH_EVENTS_H
#define SWITCH_APP_TOUCH_EVENTS_H

#include <stdbool.h>
#include <stdint.h>

enum touch_event_kind {
    TOUCH_EVENT_MOUSE_MOVE,       /* x, y normalised */
    TOUCH_EVENT_MOUSE_WARP,       /* x, y normalised */
    TOUCH_EVENT_MOUSE_BUTTON,     /* button, down */
    TOUCH_EVENT_MOUSE_WHEEL,      /* amount (multiples of 120) */
    TOUCH_EVENT_KEY,              /* vk, down */
    TOUCH_EVENT_CAMERA_CONTACT,   /* down = active */
    TOUCH_EVENT_CAMERA,           /* dx, dy, radians, zoom, pitch */
    TOUCH_EVENT_PAN,              /* x, y -> to_x, to_y normalised */
    TOUCH_EVENT_PAN_CAS,          /* y = clamped delta */
    TOUCH_EVENT_SCROLL,           /* x, y, amount, context, size, epoch */
    TOUCH_EVENT_FLING,            /* x, y, amount, context, size, epoch, owner */
    TOUCH_EVENT_STOP_FLING,
    TOUCH_EVENT_CATALOG_INFO,     /* x, y, context, size, epoch */
    TOUCH_EVENT_CLEAR_CATALOG,
    TOUCH_EVENT_CHEATS_REQUESTED,
    TOUCH_EVENT_CHEAT_MENU_HINT,
    TOUCH_EVENT_TEXT_REQUESTED,   /* x, y normalised */
    TOUCH_EVENT_NOTICE,           /* notice */
    TOUCH_EVENT_TARGET_CHOOSER    /* count targets are waiting for touch_recognizer_choose_target */
};

enum touch_notice {
    TOUCH_NOTICE_NONE = 0,
    TOUCH_NOTICE_CHOOSE_TOOL,
    TOUCH_NOTICE_TARGET_CHANGED
};

struct touch_event {
    enum touch_event_kind kind;
    float x;
    float y;
    float to_x;
    float to_y;
    float dx;
    float dy;
    float radians;
    float zoom;
    float pitch;
    int32_t amount;
    uint32_t button;
    uint32_t vk;
    uint32_t context;
    uint32_t count;
    uint64_t size;
    uint64_t epoch;
    uint64_t owner;
    bool down;
    enum touch_notice notice;
};

struct touch_event_sink {
    void *user;
    bool (*emit)(void *user, const struct touch_event *event);
};

#endif
