/* View-to-game point conversion. See view_fit.h. */
#include "view_fit.h"

#include <math.h>

static float smaller(float first, float second)
{
    return first < second ? first : second;
}

static int clamp_round(float value, int count)
{
    return (int)lroundf(fminf(fmaxf(value, 0.0f), (float)(count - 1)));
}

bool view_fit_to_game(const struct view_fit *fit, float x, float y, int *game_x, int *game_y)
{
    float scale, offset_x, offset_y, fx, fy;
    *game_x = *game_y = -1;
    if (!isfinite(x) || !isfinite(y) || fit->game_width <= 0 || fit->game_height <= 0)
        return false;
    if (fit->view_width <= 0 || fit->view_height <= 0)
        return false;
    scale = smaller(fit->view_width / (float)fit->game_width, fit->view_height / (float)fit->game_height);
    offset_x = (fit->view_width - (float)fit->game_width * scale) / 2.0f;
    offset_y = (fit->view_height - (float)fit->game_height * scale) / 2.0f;
    fx = (x * fit->view_width - offset_x) / scale;
    fy = (y * fit->view_height - offset_y) / scale;
    *game_x = clamp_round(fx, fit->game_width);
    *game_y = clamp_round(fy, fit->game_height);
    return fx >= 0 && fy >= 0 && fx < (float)fit->game_width && fy < (float)fit->game_height;
}
