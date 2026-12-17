#include "ini_values.h"
#include "gfx_ini.h"
#include <string.h>

const char launcher_default_ini[] =
    "; The Sims 2 Legacy - Switch\n"
    "; Game data lives in game/ or in the stored game.zip with game/game.zmi.\n"
    "; audio_cubic = true mixes with the cubic kernel of upstream 0.5.1 (heavier) instead of the game's linear one;\n"
    "; cas_layout = false puts the Create-a-Sim panes back where the game placed them.\n"
    "[game]\nedition = EP9\nlanguage = system\ndata = folder\naudio_cubic = false\ncas_layout = true\ngraphics_live = true\n\n"
    "; render_width x render_height is the game's screen; render_scale (25..200) sizes the 3D image,\n"
    "; upscaler = 1 restores it with FSR 1, ui_fsr = 1 passes the interface through FSR 1.\n"
    "[handheld]\n; graphics = medium\n; shadows = low\ntouch = true\nrender_width = 1280\nrender_height = 720\nrender_scale = 100\nupscaler = 0\n"
    "ui_scale = 100\nfps_limit = 30\n\n"
    "[docked]\n; graphics = high\npointer = sticks\npointer_accel = 1.0\nrender_width = 1920\nrender_height = 1080\n"
    "render_scale = 100\nupscaler = 0\nui_scale = 100\nfps_limit = 60\n\n"
    "[debug]\nlog = true\ninput_script = false\ntone = false\ncm_probe = false\nframe_stats = false\naudio = true\nasync_link = false\nframe_profile = false\nthread_profile = false\ncalib_marks = false\ngraphics_flip = 0\n";

void launcher_config_defaults(struct launcher_config *config)
{
    *config = (struct launcher_config){.edition = "EP9", .language = "system", .log = true, .audio = true,
                                       .cas_layout = true, .graphics_live = true};
    for (enum input_mode mode = INPUT_MODE_HANDHELD; mode < INPUT_MODE_COUNT; ++mode)
        config->profiles[mode] = mode_profile_default(mode);
}

static char *trim(char *line)
{
    line += strspn(line, " \t\r");
    size_t size = strlen(line);
    while (size && strchr(" \t\r", line[size - 1]))
        line[--size] = 0;
    return line;
}

/* Check UTF-8 scalars and reject ASCII control bytes other than line whitespace. */
static size_t scalar(const unsigned char *bytes, size_t left)
{
    unsigned head = bytes[0];
    if (head < 128)
        return (head >= 32 && head != 127) || head == '\n' || head == '\r' || head == '\t';
    unsigned width = head >= 0xf0 ? 4 : head >= 0xe0 ? 3 : 2;
    if (head < 0xc2 || head > 0xf4 || left < width)
        return 0;
    if ((head == 0xe0 && bytes[1] < 0xa0) || (head == 0xed && bytes[1] >= 0xa0) ||
        (head == 0xf0 && bytes[1] < 0x90) || (head == 0xf4 && bytes[1] >= 0x90))
        return 0;
    for (unsigned index = 1; index < width; ++index)
        if ((bytes[index] & 0xc0) != 0x80)
            return 0;
    return width;
}

static bool valid_bytes(const char *bytes, size_t size)
{
    for (size_t offset = 0; offset < size;) {
        size_t width = scalar((const unsigned char *)bytes + offset, size - offset);
        if (!width)
            return false;
        offset += width;
    }
    return true;
}

static enum ini_section section_name(const char *line)
{
    if (!strcmp(line, "[game]")) return INI_GAME;
    if (!strcmp(line, "[handheld]")) return INI_HANDHELD;
    if (!strcmp(line, "[docked]")) return INI_DOCKED;
    if (!strcmp(line, "[debug]")) return INI_DEBUG;
    return INI_OTHER;
}

struct ini_parse_state {
    struct launcher_config *config;
    struct ini_diagnostics *diagnostics;
    enum ini_section section;
    uint64_t seen[2];
    struct gfx_ini_mode graphics[INPUT_MODE_COUNT];
};

static void record_assignment(struct ini_parse_state *state, struct ini_assignment assignment)
{
    unsigned slot = assignment.id / 64;
    uint64_t bit = UINT64_C(1) << (assignment.id % 64);
    state->diagnostics->duplicates += (state->seen[slot] & bit) != 0;
    state->diagnostics->clamped += assignment.result == INI_VALUE_CLAMPED;
    state->seen[slot] |= bit;
}

static void assign(struct ini_parse_state *state, struct ini_assignment assignment)
{
    if (assignment.result == INI_VALUE_UNKNOWN) { ++state->diagnostics->unknown; return; }
    if (assignment.result == INI_VALUE_INVALID) { ++state->diagnostics->invalid; return; }
    record_assignment(state, assignment);
}

static bool assign_graphics(struct ini_parse_state *state, const char *key, const char *value)
{
    if (state->section != INI_HANDHELD && state->section != INI_DOCKED) return false;
    enum input_mode mode = state->section == INI_DOCKED ? INPUT_MODE_DOCKED : INPUT_MODE_HANDHELD;
    enum gfx_ini_result result = gfx_ini_assign(&state->graphics[mode], key, value);
    state->diagnostics->duplicates += result == GFX_INI_DUPLICATE;
    state->diagnostics->invalid += result == GFX_INI_INVALID;
    return result != GFX_INI_NOT_GRAPHICS;
}

static void assign_line(struct ini_parse_state *state, const char *key, const char *value)
{
    if (assign_graphics(state, key, value)) return;
    assign(state, ini_apply_value(state->config, state->section, key, value));
}

static void resolve_graphics(struct ini_parse_state *state)
{
    for (enum input_mode mode = INPUT_MODE_HANDHELD; mode < INPUT_MODE_COUNT; ++mode)
        gfx_ini_resolve(&state->graphics[mode], &state->config->profiles[mode].gfx);
}

static void line_parse(struct ini_parse_state *state, char *line)
{
    char *comment = strchr(line, ';');
    if (comment) *comment = 0;
    line = trim(line);
    if (!*line) return;
    if (*line == '[') {
        state->section = section_name(line);
        state->diagnostics->unknown += state->section == INI_OTHER;
        return;
    }
    char *equal = strchr(line, '=');
    if (!equal) {
        ++state->diagnostics->invalid;
        return;
    }
    *equal = 0;
    assign_line(state, trim(line), trim(equal + 1));
}

static void parse_lines(struct ini_parse_state *state, const char *text, size_t size)
{
    for (size_t offset = 0; offset < size;) {
        const char *start = text + offset;
        const char *newline = memchr(start, '\n', size - offset);
        size_t length = newline ? (size_t)(newline - start) : size - offset;
        offset += length + (newline != NULL);
        if (length && start[length - 1] == '\r') --length;
        if (length > INI_LINE_LIMIT) {
            ++state->diagnostics->invalid;
            continue;
        }
        char line[INI_LINE_LIMIT + 1];
        memcpy(line, start, length);
        line[length] = 0;
        line_parse(state, line);
    }
}

enum ini_status ini_parse(struct launcher_config *config, struct ini_diagnostics *diagnostics,
                          const char *text, size_t size)
{
    launcher_config_defaults(config);
    *diagnostics = (struct ini_diagnostics){0};
    if (size > INI_FILE_LIMIT) return INI_OVERSIZE;
    if (!valid_bytes(text, size)) return INI_BINARY;
    if (size >= 3 && !memcmp(text, "\xef\xbb\xbf", 3)) {
        text += 3;
        size -= 3;
    }
    struct ini_parse_state state = {.config = config, .diagnostics = diagnostics, .section = INI_OTHER};
    for (enum input_mode mode = INPUT_MODE_HANDHELD; mode < INPUT_MODE_COUNT; ++mode)
        gfx_values_clear(&state.graphics[mode].keys);
    parse_lines(&state, text, size);
    resolve_graphics(&state);
    return INI_OK;
}
