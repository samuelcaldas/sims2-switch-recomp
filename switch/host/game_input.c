#include "game_input.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>

#include "cursor_visibility.h"
#include "desktop_feed.h"
#include "exit_route_libnx.h"
#include "input.h"
#include "input_applet.h"
#include "input_pump.h"
#include "input_script.h"
#include "input_session.h"
#include "input_world.h"
#include "preferences.h"
#include "runtime_input_port.h"
#include "sims2_settings.h"
#include "startup_libnx.h"

enum { SCRIPT_LINE_CAPACITY = 512, INPUT_MARKER_LIMIT = 8, INPUT_TICK_MS = 8 };
struct game_input_state {
    struct launcher_config config;
    struct input_applet applet;
    struct input_session session;
    struct input_script script;
    struct input_world_context world_context;
    struct desktop_feed desktop;
    struct cursor_visibility cursor;
    FILE *script_file;
    unsigned logged_events;
    bool script_done, script_failed;
};

static struct game_input_state game_input;
/* Outside game_input: the game thread may still call switch_game_input_frame while it is torn down. */
static struct input_pump input_pump;
static atomic_bool pump_running;
static atomic_bool input_started; /* start succeeded and stop has not run: the first stop wins (see userAppExit) */
static atomic_bool cursor_shown;

static void emit(const char *line)
{
    svcOutputDebugString(line, strlen(line));
    launcher_log_line(line); /* the console has no debug-output reader: the file log is the evidence */
}

static void emit_input_event(unsigned count)
{
    char line[64];
    snprintf(line, sizeof line, "SIMS2_SWITCH_INPUT_EVENT n=%u", count);
    emit(line);
}

static bool script_comment_or_text(const char *line)
{
    while (*line == ' ' || *line == '\t') ++line;
    return !*line || *line == '#' || !strncmp(line, "text=", 5);
}

static bool read_script_frame(struct input_frame *frame)
{
    char line[SCRIPT_LINE_CAPACITY];
    while (fgets(line, sizeof line, game_input.script_file)) {
        size_t size = strcspn(line, "\r\n");
        line[size] = 0;
        if (script_comment_or_text(line)) continue;
        if (input_script_parse(&game_input.script, line) != SCRIPT_OK) {
            game_input.script_failed = true;
            emit("SIMS2_SWITCH_INPUT_SCRIPT error=parse");
            fclose(game_input.script_file);
            game_input.script_file = NULL;
            return false;
        }
        if (input_script_frame(&game_input.script, game_input.script.index,
                               game_input.applet.clock.now_ms(game_input.applet.clock.user), frame) == INPUT_FRAME_OK)
            return true;
        game_input.script_failed = true;
        emit("SIMS2_SWITCH_INPUT_SCRIPT error=frame");
        fclose(game_input.script_file);
        game_input.script_file = NULL;
        return false;
    }
    game_input.script_done = true;
    bool failed = ferror(game_input.script_file) != 0;
    fclose(game_input.script_file);
    game_input.script_file = NULL;
    emit(failed ? "SIMS2_SWITCH_INPUT_SCRIPT error=read" : "SIMS2_SWITCH_INPUT_SCRIPT done");
    return false;
}

static void preferences_from_ini(struct preferences *preferences, const struct launcher_config *config)
{
    preferences_defaults(preferences);
    for (enum input_mode mode = INPUT_MODE_HANDHELD; mode < INPUT_MODE_COUNT; ++mode)
        preferences->profiles[mode].acceleration_percent = config->profiles[mode].pointer_acceleration;
}

static void session_start(const struct launcher_config *config)
{
    struct runtime_input_port port = runtime_input_port_host();
    struct preferences preferences;
    struct touch_world world;
    int width, height;
    preferences_from_ini(&preferences, config);
    game_input.world_context = (struct input_world_context){&game_input.config, INPUT_MODE_HANDHELD};
    world = input_world_runtime(&game_input.world_context);
    void_input_screen_size(&width, &height);
    if (width <= 0 || height <= 0) {
        width = config->profiles[INPUT_MODE_HANDHELD].render_width;
        height = config->profiles[INPUT_MODE_HANDHELD].render_height;
    }
    input_session_init(&game_input.session, &port, NULL, &world, &preferences, width, height);
}

static bool start_pump(const struct launcher_config *config);

bool switch_game_input_start(const struct launcher_config *config)
{
    if (!config) return false;
    game_input.config = *config;
    session_start(config);
    input_applet_start(&game_input.applet);
    input_applet_log_to(&game_input.applet, emit);
    if (config->input_script) {
        game_input.script_file = fopen("sdmc:/switch/sims2/input.txt", "r");
        if (!game_input.script_file) {
            emit("SIMS2_SWITCH_INPUT_SCRIPT error=open");
            input_applet_stop(&game_input.applet);
            return false;
        }
    }
    if (!start_pump(config)) return false;
    atomic_store(&input_started, true);
    return true;
}

static enum input_frame_status next_frame(struct input_frame *frame)
{
    if (game_input.script_file && read_script_frame(frame)) return INPUT_FRAME_OK;
    return input_applet_read_frame(&game_input.applet, frame);
}

static void report_new_touch_calls(unsigned before)
{
    unsigned count = runtime_input_touch_event_count();
    if (count <= before || game_input.logged_events >= INPUT_MARKER_LIMIT) return;
    emit_input_event(count);
    ++game_input.logged_events;
}

/* One input sample, on the pump thread (never the game thread: see input_pump.h). */
static void input_tick(void *user)
{
    struct input_frame frame;
    unsigned before;
    enum input_frame_status status;
    (void)user;
    if (!atomic_load(&pump_running)) return; /* stop was requested: no HID read may start */
    before = runtime_input_touch_event_count();
    if (next_frame(&frame) != INPUT_FRAME_OK) return;
    game_input.world_context.mode = frame.mode;
    if (frame.mode == INPUT_MODE_HANDHELD && !game_input.config.profiles[frame.mode].touch)
        frame.touch_count = 0;
    status = input_session_update(&game_input.session, &frame);
    if (status != INPUT_FRAME_OK) {
        char line[80];
        snprintf(line, sizeof line, "SIMS2_SWITCH_INPUT error=session status=%d", status);
        emit(line);
        return;
    }
    report_new_touch_calls(before);
    /* USB mouse and keyboard: live input only, after the report (its pointer-intent calls are not touch events) */
    /* a pick query above can outlast a stop request: the desktop read must not start after it */
    if (!game_input.script_file && atomic_load(&pump_running))
        desktop_feed_tick(&game_input.desktop, hid_libnx_read_desktop, &game_input.session, emit);
    cursor_visibility_observe(&game_input.cursor, &frame, game_input.desktop.last_sources,
                              game_input.session.mapper.deadzone);
    atomic_store(&cursor_shown, cursor_visibility_shown(&game_input.cursor));
}

static bool start_pump(const struct launcher_config *config)
{
    struct input_pump_config pump_config = {input_tick, NULL, INPUT_TICK_MS, config->input_script, 0};
    if (!input_pump_start(&input_pump, &pump_config)) {
        emit("SIMS2_SWITCH_INPUT error=thread");
        input_applet_stop(&game_input.applet);
        return false;
    }
    atomic_store(&pump_running, true);
    emit(config->input_script ? "SIMS2_SWITCH_INPUT thread=started mode=replay" : "SIMS2_SWITCH_INPUT thread=started mode=live");
    return true;
}

/* Called by the game thread at every present: it only counts (replay pacing) and never waits. */
bool switch_game_input_cursor_shown(void)
{
    return atomic_load(&cursor_shown);
}

void switch_game_input_frame(void)
{
    if (atomic_load(&pump_running)) input_pump_present(&input_pump);
}

void switch_game_input_stop(void)
{
    /* main calls this on a normal return and userAppExit on every other way out: the first call does the work */
    if (!atomic_exchange(&input_started, false)) return;
    atomic_store(&pump_running, false);
    atomic_store(&cursor_shown, false);
    if (!input_pump_stop(&input_pump)) {
        emit("SIMS2_SWITCH_INPUT thread=abandoned"); /* a tick is stuck: its state stays alive for it */
        return;
    }
    input_session_release_desktop(&game_input.session);
    if (game_input.script_file) fclose(game_input.script_file);
    input_applet_stop(&game_input.applet);
    game_input = (struct game_input_state){0};
    emit("SIMS2_SWITCH_INPUT thread=stopped");
}

void userAppExit(void)
{
    switch_game_input_stop();
    exit_route_after_game(); /* after the stop: the pump must be gone before the process can end */
}
