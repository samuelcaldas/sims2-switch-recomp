#include <stdio.h>
#include <string.h>
#include "input_applet.h"
#include "input_script.h"
#include "runtime_fake.h"

static uint32_t context(void *user) { (void)user; return TOUCH_CONTEXT_TOWN; }
static uint64_t zero(void *user) { (void)user; return 0; }
static uint64_t epoch(void *user) { (void)user; return 1; }
static uint64_t dimensions(void *user) { (void)user; return (uint64_t)720 << 32 | 1280u; }
static uint32_t hit(void *user, float x, float y) { (void)user; (void)x; (void)y; return TOUCH_KIND_UI; }

static bool pick(void *user, float x, float y, float diameter, struct touch_pick *out)
{
    (void)user; (void)diameter;
    *out = (struct touch_pick){TOUCH_KIND_UI, x, y};
    return true;
}

static bool rewards(void *user) { (void)user; return false; }

static int targets(void *user, float x, float y, int radius, struct touch_world_target *out, int max)
{
    (void)user; (void)x; (void)y; (void)radius; (void)out; (void)max;
    return 0;
}

static bool confirm(void *user, int x, int y, int64_t key)
{
    (void)user; (void)x; (void)y; (void)key;
    return false;
}

static const struct touch_world world = {
    .context = context, .game_size = dimensions, .layout_epoch = epoch,
    .tool_token = zero, .scroll_owner = zero, .rewards = rewards,
    .hit_kind = hit, .ui_pick = pick, .targets = targets, .confirm_target = confirm
};

static bool replay(FILE *file, struct input_session *session)
{
    struct input_script script = {0};
    char line[512];
    while (fgets(line, sizeof line, file)) {
        struct input_frame frame;
        if (!strchr(line, '\n') && !feof(file))
            return false;
        if (input_script_parse(&script, line) != SCRIPT_OK ||
            input_script_frame(&script, script.index, 1000 + (uint64_t)script.index * 16, &frame) != INPUT_FRAME_OK ||
            input_session_update(session, &frame) != INPUT_FRAME_OK)
            return false;
    }
    return script.started && !ferror(file);
}

static uint32_t checksum(void)
{
    const unsigned values[] = {runtime_counts.down, runtime_counts.up, runtime_counts.warps,
                               runtime_counts.keys, runtime_counts.cameras};
    uint32_t hash = 2166136261u;
    for (unsigned index = 0; index < sizeof values / sizeof values[0]; ++index)
        hash = (hash ^ values[index]) * 16777619u;
    return hash;
}

static void emit(const char *line)
{
    svcOutputDebugString(line, strlen(line));
}

static bool run(void)
{
    static struct input_session session;
    struct input_applet input;
    struct preferences preferences;
    struct runtime_input_port port = runtime_input_port_host();
    FILE *file = fopen("sdmc:/switch/sims2/input.txt", "r");
    if (!file)
        return false;
    preferences_defaults(&preferences);
    input_session_init(&session, &port, NULL, &world, &preferences, 1280, 720);
    input_applet_start(&input);
    bool success = input_applet_update(&input, &session) == INPUT_FRAME_OK;
    input_applet_stop(&input);
    touch_recognizer_release(&session.recognizer);
    input_session_init(&session, &port, NULL, &world, &preferences, 1280, 720);
    memset(&runtime_counts, 0, sizeof runtime_counts);
    success = success && replay(file, &session);
    return fclose(file) == 0 && success;
}

int main(void)
{
    if (!run() || runtime_counts.down != 1 || runtime_counts.up != 1 ||
        !runtime_counts.warps || runtime_counts.keys != 2 || !runtime_counts.cameras) {
        char failure[128];
        snprintf(failure, sizeof failure, "SIMS2_SWITCH_INPUT error=replay down=%u up=%u warps=%u keys=%u cameras=%u",
                 runtime_counts.down, runtime_counts.up, runtime_counts.warps,
                 runtime_counts.keys, runtime_counts.cameras);
        emit(failure);
        return 1;
    }
    char message[64];
    snprintf(message, sizeof message, "SIMS2_SWITCH_INPUT_OK %08x", checksum());
    emit(message);
    return 0;
}
