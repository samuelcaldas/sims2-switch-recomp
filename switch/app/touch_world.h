/* touch_world: read-only queries the recogniser makes of the game (the Java reads them through
 * GameActivity.nativeTouch* during a gesture). Injected so the recogniser stays pure and testable.
 * Every callback is required except where noted; `user` is passed back unchanged.
 * Coordinates are normalised 0..1 over the view (panel). Sizes pack width in the low 32 bits and
 * height in the high 32 bits, as the Java did. */
#ifndef SWITCH_APP_TOUCH_WORLD_H
#define SWITCH_APP_TOUCH_WORLD_H

#include <stdbool.h>
#include <stdint.h>

/* Result of ui_pick: `kind` is a TOUCH_KIND_* mask, (x, y) the snapped normalised point. */
struct touch_pick {
    uint32_t kind;
    float x;
    float y;
};

/* One selectable world target (GameActivity.WorldTarget). Name is UTF-8, not NUL terminated. */
struct touch_world_target {
    int x;
    int y;
    int anchor_x;
    int anchor_y;
    int64_t key; /* -1 is the ground */
    uint8_t name[48];
    uint32_t name_length;
};

struct touch_world {
    void *user;
    uint32_t (*context)(void *user);
    uint64_t (*tool_token)(void *user);
    uint64_t (*game_size)(void *user);
    uint64_t (*layout_epoch)(void *user);
    uint64_t (*scroll_owner)(void *user);
    bool (*rewards)(void *user);
    uint32_t (*hit_kind)(void *user, float x, float y);
    /* Returns false when nothing was picked (the Java null result). */
    bool (*ui_pick)(void *user, float x, float y, float diameter, struct touch_pick *out);
    /* Fills up to `max` targets near (x, y); returns the count (0 = none). */
    int (*targets)(void *user, float x, float y, int radius, struct touch_world_target *out, int max);
    bool (*confirm_target)(void *user, int x, int y, int64_t key);
};

#endif
