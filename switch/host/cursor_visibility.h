/* cursor_visibility: whether the game's original cursor should be drawn, from what the player used last.
 *
 * Purpose: the touch screen needs no cursor, the stick, the A/X buttons and a USB mouse do. Fed once per input
 * tick (8 ms) from the input frame and the desktop source bits of that tick.
 * Rules: starts hidden. A finger on the screen hides it. The left stick outside the dead zone, a new press of
 * A or X, or the USB mouse (DESKTOP_SOURCE_MOUSE) shows it; the mouse wins over a finger in the same tick.
 * The right stick, the triggers, L/R and the keyboard change nothing. A finger still down beats the pad in the
 * same tick. NaN or infinite sticks and a NULL frame change nothing. Pure and not thread-safe: one thread feeds
 * it; the result is published through an atomic by the caller.
 */
#ifndef SWITCH_HOST_CURSOR_VISIBILITY_H
#define SWITCH_HOST_CURSOR_VISIBILITY_H

#include <stdbool.h>
#include <stdint.h>

#include "input_frame.h"

struct cursor_visibility {
    bool shown;
    uint32_t previous_buttons;
};

void cursor_visibility_init(struct cursor_visibility *visibility);

/* desktop_sources: the desktop_source bits that produced an event in this tick; deadzone: the pad mapper's. */
void cursor_visibility_observe(struct cursor_visibility *visibility, const struct input_frame *frame,
                               unsigned desktop_sources, float deadzone);

bool cursor_visibility_shown(const struct cursor_visibility *visibility);

#endif
