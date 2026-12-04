/* display_settings: UI scale, frame-rate limit and render scale stored in the game's
 * Config/userProps.xml, read and written in the format of android/host/sims2_settings.c.
 *
 * Purpose: keep the Switch port's display options in the file the game itself saves, so the
 * Android and Switch settings stay one format. Keys (AnyUint32): s2UIScale, s2FrameRateLimit,
 * s2RenderScale; AnyString activeDeviceDisplayMode is written when display_mode is non-empty.
 * Load: tolerant like the Android startup (first match, atoi; absent or non-positive keeps the
 * default; then clamp). Limits: file at most 4 MiB. Save: strict like persist_ui_scale (file
 * must exist, be 1..4 MiB and contain the opening and closing property-set tags), atomic via
 * file_system.write_atomic, the value re-read before writing. Clamps (file path): UI scale 100..300,
 * render scale 25..200, frame rate 0 or 15..240. The S2_* environment override on Android clamps frame
 * rate to 5..240; that override is not ported.
 * Failure: display_status; on any non-OK load the settings are the defaults.
 */
#ifndef SWITCH_APP_DISPLAY_SETTINGS_H
#define SWITCH_APP_DISPLAY_SETTINGS_H

#include "file_system.h"

#define DISPLAY_UI_SCALE_MIN 100
#define DISPLAY_UI_SCALE_MAX 300
#define DISPLAY_UI_SCALE_DEFAULT 300
#define DISPLAY_FRAME_RATE_MIN 15
#define DISPLAY_FRAME_RATE_MAX 240
#define DISPLAY_FRAME_RATE_DEFAULT 60
#define DISPLAY_RENDER_SCALE_MIN 25
#define DISPLAY_RENDER_SCALE_MAX 200
#define DISPLAY_RENDER_SCALE_DEFAULT 100
#define DISPLAY_MODE_BYTES 48
#define DISPLAY_FILE_LIMIT (4 * 1024 * 1024)

struct display_settings {
    int ui_scale, frame_rate_limit, render_scale;
    char display_mode[DISPLAY_MODE_BYTES]; /* "WxHx32x60" style; empty means do not write */
};

enum display_status {
    DISPLAY_OK = 0,
    DISPLAY_MISSING,      /* no file: defaults */
    DISPLAY_TOO_LARGE,    /* over 4 MiB */
    DISPLAY_CORRUPT,      /* save only: empty, or tags missing, or an element is damaged */
    DISPLAY_IO_ERROR,
    DISPLAY_BAD_ARGUMENT
};

void display_settings_defaults(struct display_settings *settings);

/* Clamp every field into its range (frame rate: 0 stays 0, 1..14 becomes 15). */
void display_settings_clamp(struct display_settings *settings);

enum display_status display_settings_load(struct display_settings *settings, const struct file_system *files,
                                          const char *props_path);

enum display_status display_settings_save(const struct display_settings *settings, const struct file_system *files,
                                          const char *props_path);

#endif
