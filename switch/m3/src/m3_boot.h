/* M3 boot sequence (spike, not playable): bind the guest memory, start the game thread, call the host. */
#ifndef SWITCH_M3_BOOT_H
#define SWITCH_M3_BOOT_H

#include <stddef.h>

#define M3_GAME_STACK_BYTES (64u << 20)
#define M3_GAME_ROOT "sdmc:/switch/sims2/game"
#define M3_USER_DATA "sdmc:/switch/sims2/userdata"
#define M3_IMAGES "sdmc:/switch/sims2/images"
/* Optional stored game ZIP, read in place through its index (tools/build_switch_zip_index.py). */
#define M3_GAME_ZIP "sdmc:/switch/sims2/game.zip"
#define M3_GAME_ZIP_INDEX M3_GAME_ROOT "/game.zmi"

struct m3_boot_deps {
    void (*emit_line)(const char *line);
    int (*bind_memory)(void);                                   /* sizes the pool (pool_plan_chunks) and binds guest_mem_switch to svc_port_libnx() */
    int (*start_game_thread)(void (*entry)(void *), void *arg, size_t stack_bytes); /* 0 or -errno */
    int (*game_main)(const char *game, const char *data, const char *images, int selftest);
    void (*after_start)(void);                                  /* heartbeat on device; no-op in tests */
};

/* Returns 0, or a negative errno from the failed step. Prints SIMS2_SWITCH_BOOT_OK first. */
int m3_boot_run(const struct m3_boot_deps *deps);

/* Thread body: game_main with the Android-form command line, then STOP guest-exit <code>. */
void m3_boot_game_entry(void *deps);

#endif
