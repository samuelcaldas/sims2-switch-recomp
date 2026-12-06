/* switch_screen_size: the game's screen size on the Switch, from the active launcher profile.
 *
 * The launcher exports the [handheld]/[docked] render_width x render_height as S2_SCREEN_WIDTH and
 * S2_SCREEN_HEIGHT (apply_settings_libnx.c); the host renders the game at that size, as Android renders at
 * the phone's physical size. Absent or malformed values give 1280x720 (the default nwindow); values are
 * clamped to 320x240..1920x1080, the range the INI accepts. */
#ifndef SWITCH_SCREEN_SIZE_H
#define SWITCH_SCREEN_SIZE_H

#define SWITCH_SCREEN_DEFAULT_WIDTH 1280
#define SWITCH_SCREEN_DEFAULT_HEIGHT 720
#define SWITCH_SCREEN_MIN_WIDTH 320
#define SWITCH_SCREEN_MIN_HEIGHT 240
#define SWITCH_SCREEN_MAX_WIDTH 1920
#define SWITCH_SCREEN_MAX_HEIGHT 1080

/* Parse a width and height (decimal text, NULL allowed); both fall back together when either is invalid. */
void switch_screen_size_parse(const char *width_text, const char *height_text, int *width, int *height);
/* switch_screen_size_parse of S2_SCREEN_WIDTH / S2_SCREEN_HEIGHT. */
void switch_screen_size_from_env(int *width, int *height);

#endif
