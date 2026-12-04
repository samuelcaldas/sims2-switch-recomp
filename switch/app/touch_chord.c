/* touch_recognizer: chord tracking (quick multi finger taps) and the three finger floor swipe. */
#include <string.h>

#include "touch_internal.h"

void touch_chord_set(struct touch_recognizer *recognizer, uint32_t id, float x, float y)
{
    for (int index = 0; index < INPUT_FRAME_MAX_TOUCH_POINTS; ++index) {
        struct touch_contact *slot = &recognizer->chord_points[index];
        if (slot->used && slot->id != id)
            continue;
        *slot = (struct touch_contact){true, id, x, y};
        return;
    }
}

void touch_chord_clear(struct touch_recognizer *recognizer)
{
    memset(recognizer->chord_points, 0, sizeof recognizer->chord_points);
}

static struct touch_contact *chord_get(struct touch_recognizer *recognizer, uint32_t id)
{
    for (int index = 0; index < INPUT_FRAME_MAX_TOUCH_POINTS; ++index)
        if (recognizer->chord_points[index].used && recognizer->chord_points[index].id == id)
            return &recognizer->chord_points[index];
    return NULL;
}

static int chord_size(const struct touch_recognizer *recognizer)
{
    int total = 0;
    for (int index = 0; index < INPUT_FRAME_MAX_TOUCH_POINTS; ++index)
        total += recognizer->chord_points[index].used;
    return total;
}

bool touch_any_key_held(const struct touch_recognizer *recognizer)
{
    for (int index = 0; index < TOUCH_MAX_KEYS; ++index)
        if (recognizer->keys[index].count > 0)
            return true;
    return false;
}

static void drop_chord_if_moved(struct touch_recognizer *recognizer)
{
    for (uint32_t index = 0; index < recognizer->contact_count && recognizer->flag.chord_possible; ++index) {
        const struct touch_contact *now = &recognizer->contacts[index];
        const struct touch_contact *origin = chord_get(recognizer, now->id);
        if (origin != NULL && hypotf(now->x - origin->x, now->y - origin->y)
            > touch_threshold(recognizer) * TOUCH_CHORD_SLOP_FACTOR)
            recognizer->flag.chord_possible = false;
    }
}

/* TouchLayer.trackChord: a chord is up to three fingers that stay put and lift quickly.
 * `is_down` is true for ACTION_DOWN and ACTION_POINTER_DOWN of finger `id`. */
void touch_track_chord(struct touch_recognizer *recognizer, bool is_down, uint32_t id)
{
    struct touch_flags *flag = &recognizer->flag;
    struct touch_contact *added = touch_find_contact(recognizer, id);
    bool first_finger = is_down && recognizer->contact_count == 1;
    if (first_finger) {
        touch_chord_clear(recognizer);
        flag->chord_possible = true;
        recognizer->chord_time = recognizer->now_ms;
    }
    if (is_down && added != NULL) {
        touch_chord_set(recognizer, id, added->x, added->y);
        flag->chord_possible &= chord_size(recognizer) <= 3;
    }
    if (recognizer->now_ms - recognizer->chord_time > TOUCH_CHORD_LIFETIME_MS || flag->held
        || touch_any_key_held(recognizer)
        || (!first_finger && (flag->dragging || flag->long_pressed || recognizer->pending.active)))
        flag->chord_possible = false;
    drop_chord_if_moved(recognizer);
}

void touch_track_tap(struct touch_recognizer *recognizer)
{
    struct touch_contact *contact = touch_find_contact(recognizer, recognizer->pointer);
    if (contact != NULL && hypotf(contact->x - recognizer->gesture_x, contact->y - recognizer->gesture_y)
        > touch_threshold(recognizer))
        recognizer->flag.tap_moved = true;
}

/* Returns the swipe direction when finger `index` moved far and straight enough, else 0 with
 * *valid cleared (the whole gesture waits). */
static int finger_direction(struct touch_recognizer *recognizer, uint32_t index, bool *valid)
{
    const struct touch_contact *now = &recognizer->contacts[index];
    const struct touch_contact *origin = chord_get(recognizer, now->id);
    float dx, dy;
    *valid = false;
    if (origin == NULL)
        return 0;
    dx = now->x - origin->x;
    dy = now->y - origin->y;
    if (fabsf(dy) < TOUCH_FLOOR_SWIPE_DP * recognizer->config.density
        || fabsf(dx) > fabsf(dy) * TOUCH_FLOOR_SWIPE_RATIO)
        return 0;
    *valid = true;
    return dy < 0 ? -1 : 1;
}

/* TouchLayer.java:758-769. Returns true (the move was consumed by the floor swipe). */
bool touch_on_floor_swipe_move(struct touch_recognizer *recognizer)
{
    int direction = 0;
    if (!touch_stable_origin(recognizer) || recognizer->contact_count != 3) {
        recognizer->flag.floor_swipe = false;
        return true;
    }
    if (recognizer->flag.floor_done)
        return true;
    for (uint32_t index = 0; index < 3; ++index) {
        bool valid;
        int next = finger_direction(recognizer, index, &valid);
        if (!valid || (direction != 0 && direction != next))
            return true;
        direction = next;
    }
    touch_key_tap(recognizer, direction < 0 ? TOUCH_VK_PAGE_UP : TOUCH_VK_PAGE_DOWN);
    recognizer->flag.floor_done = true;
    return true;
}
