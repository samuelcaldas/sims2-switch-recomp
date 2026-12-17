#ifndef SWITCH_LAUNCHER_INI_PARSE_H
#define SWITCH_LAUNCHER_INI_PARSE_H

#include <stddef.h>
#include "mode_profile.h"

#define INI_FILE_LIMIT (16 * 1024u)
#define INI_LINE_LIMIT 256u
#define LAUNCHER_INI_FILE "sims2.ini"
#define LAUNCHER_LANGUAGE_CAPACITY 16

enum launcher_data { LAUNCHER_FOLDER, LAUNCHER_ZIP };
enum ini_status { INI_OK, INI_BINARY, INI_OVERSIZE };

struct launcher_config {
    enum launcher_data data;
    char edition[8], language[LAUNCHER_LANGUAGE_CAPACITY];
    struct mode_profile profiles[INPUT_MODE_COUNT];
    bool log, input_script, tone, cm_probe, frame_stats;
    bool audio_cubic; /* [game] audio_cubic = true: exports PORT_OPTION_AUDIO_CUBIC=1, the cubic mixing kernel of upstream 0.5.1-dev; default false = the game's own linear kernel */
    bool cas_layout; /* [game] cas_layout = false: exports PORT_OPTION_CAS_LAYOUT=0, the Create-a-Sim panes keep the game's own placement; default true = the 0.5.1-dev pane moves run */
    bool audio; /* [debug] audio = false: null sink only, audout never opened */
    bool frame_profile; /* [debug] frame_profile = true: the port's own [s2r-frame] breakdown of slow frames, off by default */
    bool calib_marks; /* [debug] calib_marks = true: corner squares and frames drawn over every frame so a screenshot gives exact touch points (tools/calib_marks.py), off by default */
    bool thread_profile; /* [debug] thread_profile = true: one [thread-profile] line per 2 s with each thread's cores and CPU share, off by default */
    bool async_link; /* [debug] async_link = true: background GL program linkers (surfaceless contexts), off by default */
    bool graphics_live; /* [game] graphics_live = false: apply graphics only at startup */
    unsigned graphics_flip; /* [debug] graphics_flip = N: alternate modes every N seconds */
};

struct ini_diagnostics {
    unsigned unknown, invalid, duplicates, clamped;
};

extern const char launcher_default_ini[];
void launcher_config_defaults(struct launcher_config *config);

/* ASCII keys/values within UTF-8 text. Whole-file failures restore defaults;
 * line failures retain earlier settings. Last valid value wins. */
enum ini_status ini_parse(struct launcher_config *config, struct ini_diagnostics *diagnostics,
                          const char *text, size_t size);

#endif
