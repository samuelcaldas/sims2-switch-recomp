/* view_fit: view-normalised point to game pixels, undoing the aspect-preserving present fit.
 *
 * Purpose: the same arithmetic as view_to_game() in android/host/android_main.c, so touch and
 * pointer positions land on the same game pixel on Switch. The game image is scaled by
 * min(view_w / game_w, view_h / game_h) and centred; the result is clamped to the game bounds.
 * Return value: true when the point is inside the image; false when it is in the letterbox. Invalid
 * input (non-finite point, a non-positive size) returns false and sets both outputs to -1.
 */
#ifndef SWITCH_HOST_VIEW_FIT_H
#define SWITCH_HOST_VIEW_FIT_H

#include <stdbool.h>

struct view_fit {
    int game_width, game_height;
    float view_width, view_height;
};

bool view_fit_to_game(const struct view_fit *fit, float x, float y, int *game_x, int *game_y);

#endif
