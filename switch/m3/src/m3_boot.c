#include <errno.h>
#include <stdio.h>

#include "m3_boot.h"
#include "sims2_edition.h"
#include "switch_milestone.h"

#define BOOT_MARKER "SIMS2_SWITCH_BOOT_OK"
#define COMMAND_CAPACITY 512
#define CODE_CAPACITY 16

extern const char *void_command_line;

static int fail_stage(const char *stage, int error)
{
    switch_milestone_stop("host-stage-failed", stage);
    return error < 0 ? error : -error;
}

static int stage_error(int result)
{
    return result ? (result < 0 ? result : -EIO) : 0;
}

int m3_boot_run(const struct m3_boot_deps *deps)
{
    deps->emit_line(BOOT_MARKER);
    int bound = deps->bind_memory();
    if (bound)
        return fail_stage("bind", stage_error(bound));
    int started = deps->start_game_thread(m3_boot_game_entry, (void *)deps, M3_GAME_STACK_BYTES);
    if (started)
        return fail_stage("game-thread", stage_error(started));
    deps->after_start();
    return 0;
}

void m3_boot_game_entry(void *context)
{
    static char command_line[COMMAND_CAPACITY];
    const struct m3_boot_deps *deps = context;
    snprintf(command_line, sizeof command_line, "\"%s\" ", s2_game_image_path());
    void_command_line = command_line;
    int code = deps->game_main(M3_GAME_ROOT, M3_USER_DATA, M3_IMAGES, 0);
    char detail[CODE_CAPACITY];
    snprintf(detail, sizeof detail, "%d", code);
    switch_milestone_stop("guest-exit", detail);
}
