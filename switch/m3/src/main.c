/* M3 NRO entry (spike, not playable): runs the lifted game on a 64 MiB game thread. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "../../audio/tone_440.h"
#include "../../platform/backing_config.h"
#include "../../platform/guest_mem_switch.h"
#include "../../platform/pool_plan.h"
#include "../../platform/svc_port_libnx.h"
#include "../../runtime/switch_build_id.h"
#include "../../runtime/switch_ipc_guard_libnx.h"
#include "../../runtime/switch_milestone.h"
#include "../../runtime/switch_thread_profile_libnx.h"
#include "../../runtime/switch_trace.h"
#include "../../runtime/switch_zip_env.h"
#include "../../src/heartbeat.h"
#include "switch_frame_stats.h"
#include "m3_boot.h"
#include "startup_libnx.h"
#include "game_input.h"

#define PAGES_PER_CHUNK (SWITCH_CHUNK_BYTES / 4096u)
#define CHUNK_MAP_CAPACITY 160
#define CHUNK_MAP_PERIOD_TICKS 60u
#define GAME_THREAD_PRIORITY 0x2C
#define GAME_THREAD_CORE (-2)
#define LINE_CAPACITY 96
#define GUARD_LINE_CAPACITY 192

int void_game_main(const char *game, const char *data, const char *images, int selftest);
void void_fs_handle_stats(uint32_t *live, uint32_t *peak);

/* Debug output: svcOutputDebugString plus launcher file_log when open. */
static void emit_debug_line(const char *line)
{
    svcOutputDebugString(line, strlen(line));
    launcher_log_line(line);
}

/* svc_port_libnx already mirrors to file_log via svc_port_emit_marker. */
static void emit_svc_debug_only(const char *line)
{
    svcOutputDebugString(line, strlen(line));
}

/* The host can still allocate bytes in one piece (probe: allocate and free; nothing is touched). */
static int heap_fits(uint64_t bytes, void *context)
{
    (void)context;
    void *probe = malloc((size_t)bytes);
    free(probe);
    return probe != NULL;
}

static int bind_pool(size_t chunks)
{
    char line[LINE_CAPACITY];
    int result = guest_mem_switch_bind(svc_port_libnx(), chunks * PAGES_PER_CHUNK);
    snprintf(line, sizeof line, "SIMS2_SWITCH_POOL chunks=%zu chunk_mib=%u pool_mib=%zu reserve_mib=%u result=%d",
             chunks, (unsigned)(SWITCH_CHUNK_BYTES >> 20), chunks * (SWITCH_CHUNK_BYTES >> 20),
             (unsigned)(SWITCH_HOST_RESERVE_BYTES >> 20), result);
    emit_debug_line(line);
    return result;
}

/* E16: the pool is as large as the heap can spare while the rest of the process keeps its reserve. A pool that cannot be
 * allocated after all (fragmentation) is retried one chunk smaller, down to SWITCH_BACKING_MIN_CHUNKS. */
static int bind_memory(void)
{
    size_t chunks = pool_plan_chunks(heap_fits, NULL, SWITCH_CODEMEM_MAX_OBJECTS, SWITCH_BACKING_MIN_CHUNKS,
                                     SWITCH_CHUNK_BYTES, SWITCH_HOST_RESERVE_BYTES);
    int result = bind_pool(chunks);
    while (result == -ENOMEM && chunks > SWITCH_BACKING_MIN_CHUNKS)
        result = bind_pool(--chunks);
    return result;
}

static void game_thread_body(void *context)
{
    char line[LINE_CAPACITY];
    snprintf(line, sizeof line, "SIMS2_SWITCH_GAME_THREAD stack_sz=%zu", (size_t)threadGetSelf()->stack_sz);
    emit_debug_line(line);
    int profile_slot = switch_thread_profile_register_self("game");
    m3_boot_game_entry(context);
    switch_thread_profile_release(profile_slot);
}

static int start_game_thread(void (*entry)(void *), void *arg, size_t stack_bytes)
{
    static Thread game_thread;
    (void)entry;
    Result created = threadCreate(&game_thread, game_thread_body, arg, NULL, stack_bytes,
                                  GAME_THREAD_PRIORITY, GAME_THREAD_CORE);
    if (R_FAILED(created))
        return -ENOMEM;
    Result started = threadStart(&game_thread);
    return R_FAILED(started) ? -EIO : 0;
}

static void sleep_milliseconds(uint32_t milliseconds)
{
    enum { APPLET_POLL_MS = 16 };
    while (milliseconds) {
        uint32_t step = milliseconds < APPLET_POLL_MS ? milliseconds : APPLET_POLL_MS;
        appletMainLoop();
        svcSleepThread((int64_t)step * 1000000);
        milliseconds -= step;
    }
}

static void observe_guest_mem(const char *point, long long first, long long second)
{
    switch_trace(point, "first=%lld second=%lld", first, second);
}

/* The mapped chunks and what each holds: when the live count changes and once a minute (diagnostic, may be stale). */
static void emit_chunk_map(size_t live_chunks)
{
    static size_t logged_live = (size_t)-1;
    static unsigned ticks;
    char line[CHUNK_MAP_CAPACITY];
    if (live_chunks == logged_live && ++ticks % CHUNK_MAP_PERIOD_TICKS != 0)
        return;
    logged_live = live_chunks;
    int prefix = snprintf(line, sizeof line, "SIMS2_SWITCH_CHUNKS ");
    guest_mem_switch_describe(line + prefix, sizeof line - (size_t)prefix);
    emit_debug_line(line);
}

static void heartbeat_with_backing(const char *line)
{
    struct backing_stats stats = {0, 0};
    char text[LINE_CAPACITY];
    emit_debug_line(line);
    if (switch_trace_progress(text, sizeof text) > 0)
        emit_debug_line(text);
    guest_mem_switch_stats(&stats);
    snprintf(text, sizeof text, "SIMS2_SWITCH_BACKING live=%zu peak=%zu", stats.live_chunks, stats.peak_chunks);
    emit_debug_line(text);
    emit_chunk_map(stats.live_chunks);
    uint32_t fs_live = 0, fs_peak = 0;
    void_fs_handle_stats(&fs_live, &fs_peak);
    snprintf(text, sizeof text, "SIMS2_SWITCH_FS open=%u peak=%u", fs_live, fs_peak);
    emit_debug_line(text);
    char guard[GUARD_LINE_CAPACITY];
    if (switch_ipc_guard_format(guard, sizeof guard) > 0)
        emit_debug_line(guard);
    switch_thread_profile_tick(emit_debug_line);
}

static void run_heartbeat(void)
{
    struct heartbeat_deps heartbeat = {sleep_milliseconds, heartbeat_with_backing};
    heartbeat_run(&heartbeat, UINT32_MAX);
}

static int load_debug_ini(struct launcher_config *cfg)
{
    FILE *fp = fopen(LAUNCHER_ROOT "/" LAUNCHER_INI_FILE, "rb");
    if (!fp)
        return 0;
    char text[INI_FILE_LIMIT + 1];
    size_t n = fread(text, 1, INI_FILE_LIMIT, fp);
    fclose(fp);
    text[n] = '\0';
    struct ini_diagnostics diag;
    launcher_config_defaults(cfg);
    ini_parse(cfg, &diag, text, n);
    return 1;
}

static void wait_and_refill_tone(struct tone_440 *tone)
{
    for (int i = 2; i < 24; i++) {
        AudioOutBuffer *rel = NULL;
        u32 cnt = 0;
        if (R_FAILED(audoutWaitPlayFinish(&rel, &cnt, UINT64_MAX)) || !rel)
            break;
        tone_440_fill(tone, (int16_t *)rel->buffer, 4096);
        audoutAppendAudioOutBuffer(rel);
    }
}

static void play_tone_buffers(struct tone_440 *tone)
{
    static int16_t pcm[2][4096 * 2] __attribute__((aligned(0x1000)));
    AudioOutBuffer bufs[2];
    for (int i = 0; i < 2; i++) {
        tone_440_fill(tone, pcm[i], 4096);
        bufs[i] = (AudioOutBuffer){.buffer = pcm[i], .buffer_size = sizeof pcm[i], .data_size = sizeof pcm[i]};
        audoutAppendAudioOutBuffer(&bufs[i]);
    }
    wait_and_refill_tone(tone);
}

static int maybe_run_debug_tone(void)
{
    struct launcher_config cfg;
    if (!load_debug_ini(&cfg) || !cfg.tone)
        return 0;
    if (R_FAILED(audoutInitialize()) || R_FAILED(audoutStartAudioOut()))
        return 1;
    struct tone_440 tone = {1, 0};
    play_tone_buffers(&tone);
    audoutStopAudioOut();
    audoutExit();
    emit_debug_line("SIMS2_SWITCH_TONE_DONE");
    return 1;
}

static void probe_single_code_memory(const char *tag, uint8_t *buf, size_t bytes)
{
    Handle handle = INVALID_HANDLE;
    Result rc = svcCreateCodeMemory(&handle, buf, bytes);
    char line[96];
    snprintf(line, sizeof line, "%s size=0x%zx result=0x%x", tag, bytes, (unsigned)R_VALUE(rc));
    emit_debug_line(line);
    if (R_SUCCEEDED(rc))
        svcCloseHandle(handle);
}

static void close_handles(Handle *handles, size_t count)
{
    for (size_t i = 0; i < count; i++)
        svcCloseHandle(handles[i]);
}

static size_t create_2m_batch(uint8_t *buf, size_t max_chunks, Handle *handles, Result *last_rc)
{
    enum { CHUNK_2M = 2u * 1024u * 1024u };
    size_t created = 0;
    for (size_t i = 0; i < max_chunks; i++) {
        *last_rc = svcCreateCodeMemory(&handles[i], buf + i * CHUNK_2M, CHUNK_2M);
        if (R_FAILED(*last_rc))
            break;
        created++;
    }
    return created;
}

static void probe_two_mib_create_only(uint8_t *buf, size_t max_chunks)
{
    Handle handles[32];
    Result last_rc = 0;
    size_t created = create_2m_batch(buf, max_chunks, handles, &last_rc);
    char line[96];
    snprintf(line, sizeof line, "SIMS2_CM_PROBE_2M count=%zu result=0x%x", created, (unsigned)R_VALUE(last_rc));
    emit_debug_line(line);
    close_handles(handles, created);
}

static int find_and_map_obj(Handle handle, size_t bytes, void **out_dst, const char **out_stage, Result *out_rc)
{
    virtmemLock();
    *out_dst = virtmemFindCodeMemory(bytes, 0x1000);
    if (!*out_dst) {
        virtmemUnlock();
        *out_stage = "find";
        return *out_rc = 0;
    }
    *out_rc = svcControlCodeMemory(handle, CodeMapOperation_MapOwner, *out_dst, bytes, Perm_Rw);
    virtmemUnlock();
    if (R_FAILED(*out_rc))
        *out_stage = "map";
    return R_SUCCEEDED(*out_rc);
}

static int create_and_map_obj(uint8_t *buf, size_t bytes, Handle *out_h, void **out_dst,
                              const char **out_stage, Result *out_rc)
{
    *out_rc = svcCreateCodeMemory(out_h, buf, bytes);
    if (R_FAILED(*out_rc)) {
        *out_stage = "create";
        return 0;
    }
    if (!find_and_map_obj(*out_h, bytes, out_dst, out_stage, out_rc)) {
        svcCloseHandle(*out_h);
        return 0;
    }
    return 1;
}

static const char *stage_to_syscall(const char *stage)
{
    if (strcmp(stage, "create") == 0)
        return "svcCreateCodeMemory";
    if (strcmp(stage, "find") == 0)
        return "virtmemFindCodeMemory";
    if (strcmp(stage, "map") == 0)
        return "svcControlCodeMemory";
    return "none";
}

static void unmap_and_close_all(Handle *handles, void **dsts, size_t count, size_t bytes)
{
    for (size_t i = 0; i < count; i++) {
        svcControlCodeMemory(handles[i], CodeMapOperation_UnmapOwner, dsts[i], bytes, 0);
        svcCloseHandle(handles[i]);
    }
}

static size_t map_2m_batch(uint8_t *buf, size_t max_chunks, Handle *handles, void **dsts, const char **stage, Result *rc)
{
    enum { CHUNK_2M = 2u * 1024u * 1024u };
    size_t mapped = 0;
    for (size_t i = 0; i < max_chunks; i++) {
        if (!create_and_map_obj(buf + i * CHUNK_2M, CHUNK_2M, &handles[i], &dsts[i], stage, rc))
            break;
        mapped++;
    }
    return mapped;
}

static void probe_two_mib_create_and_map(uint8_t *buf, size_t max_chunks)
{
    enum { CHUNK_2M = 2u * 1024u * 1024u };
    Handle handles[32];
    void *dsts[32];
    const char *stage = "none";
    Result last_rc = 0;
    size_t mapped = map_2m_batch(buf, max_chunks, handles, dsts, &stage, &last_rc);
    char line[128];
    snprintf(line, sizeof line, "SIMS2_CM_PROBE_MAP count=%zu op=%s result=0x%x", mapped, stage_to_syscall(stage), (unsigned)R_VALUE(last_rc));
    emit_debug_line(line);
    unmap_and_close_all(handles, dsts, mapped, CHUNK_2M);
}

static void probe_partial_chunk(uint8_t *buf, size_t bytes)
{
    Handle handle = INVALID_HANDLE;
    void *dst = NULL;
    const char *stage = "map";
    Result rc = 0;
    int ok = create_and_map_obj(buf, bytes, &handle, &dst, &stage, &rc);
    const char *op = ok ? "svcControlCodeMemory" : stage_to_syscall(stage);
    char line[128];
    snprintf(line, sizeof line, "SIMS2_CM_PROBE_PARTIAL op=%s size=0x%zx result=0x%x",
             op, bytes, (unsigned)R_VALUE(rc));
    emit_debug_line(line);
    if (ok)
        unmap_and_close_all(&handle, &dst, 1, bytes);
}

static void emit_r3_large(size_t bytes, const char *stage, Result rc)
{
    char line[128];
    snprintf(line, sizeof line, "SIMS2_CM_PROBE_LARGE size=0x%zx stage=%s result=0x%x",
             bytes, stage, (unsigned)R_VALUE(rc));
    emit_debug_line(line);
}

static int alloc_large_buf(size_t bytes, uint8_t **out_buf)
{
    *out_buf = aligned_alloc(0x1000, bytes);
    if (!*out_buf) {
        emit_r3_large(bytes, "alloc", 0);
        return 0;
    }
    memset(*out_buf, 0, bytes);
    return 1;
}

static void probe_large_code_memory(size_t bytes)
{
    uint8_t *buf = NULL;
    if (!alloc_large_buf(bytes, &buf))
        return;
    Handle handle = INVALID_HANDLE;
    void *dst = NULL;
    const char *stage = "ok";
    Result rc = 0;
    if (create_and_map_obj(buf, bytes, &handle, &dst, &stage, &rc)) {
        rc = svcControlCodeMemory(handle, CodeMapOperation_UnmapOwner, dst, bytes, 0);
        svcCloseHandle(handle);
        stage = R_FAILED(rc) ? "unmap" : "ok";
    }
    free(buf);
    emit_r3_large(bytes, stage, rc);
}

static void cleanup_64m_multi(uint8_t **bufs, Handle *handles, void **dsts, size_t count,
                              size_t bytes, const char **stage, Result *last_rc)
{
    for (size_t i = 0; i < count; i++) {
        Result urc = svcControlCodeMemory(handles[i], CodeMapOperation_UnmapOwner, dsts[i], bytes, 0);
        if (R_FAILED(urc) && strcmp(*stage, "ok") == 0) {
            *stage = "unmap";
            *last_rc = urc;
        }
        svcCloseHandle(handles[i]);
        free(bufs[i]);
    }
}

static size_t alloc_and_map_64m_batch(size_t max_objs, uint8_t **bufs, Handle *handles, void **dsts, const char **stage, Result *last_rc)
{
    enum { SIZE_64M = 0x4000000u };
    size_t count = 0;
    for (size_t i = 0; i < max_objs && i < 10; i++) {
        bufs[i] = aligned_alloc(0x1000, SIZE_64M);
        if (!bufs[i]) {
            *stage = "alloc";
            break;
        }
        memset(bufs[i], 0, SIZE_64M);
        if (!create_and_map_obj(bufs[i], SIZE_64M, &handles[i], &dsts[i], stage, last_rc)) {
            free(bufs[i]);
            break;
        }
        count++;
    }
    return count;
}

static void probe_sixty_four_mib_multi(size_t max_objs)
{
    enum { SIZE_64M = 0x4000000u };
    uint8_t *bufs[10];
    Handle handles[10];
    void *dsts[10];
    const char *stage = "ok";
    Result last_rc = 0;
    size_t count = alloc_and_map_64m_batch(max_objs, bufs, handles, dsts, &stage, &last_rc);
    cleanup_64m_multi(bufs, handles, dsts, count, SIZE_64M, &stage, &last_rc);
    char line[128];
    snprintf(line, sizeof line, "SIMS2_CM_PROBE_64M_MULTI count=%zu stage=%s result=0x%x", count, stage, (unsigned)R_VALUE(last_rc));
    emit_debug_line(line);
}

static void run_cm_probe_r2(uint8_t *buf)
{
    enum { MAX_2M_CHUNKS = 32, SIZE_20M = 20u * 1024u * 1024u,
           SIZE_64M = 64u * 1024u * 1024u, SIZE_PARTIAL = 0xf000u };
    probe_two_mib_create_only(buf, MAX_2M_CHUNKS);
    probe_two_mib_create_and_map(buf, MAX_2M_CHUNKS);
    probe_single_code_memory("SIMS2_CM_PROBE_20M", buf, SIZE_20M);
    probe_single_code_memory("SIMS2_CM_PROBE_64M", buf, SIZE_64M);
    probe_partial_chunk(buf, SIZE_PARTIAL);
    emit_debug_line("SIMS2_CM_PROBE_DONE");
}

static void run_cm_probe_r3(void)
{
    enum { SIZE_64M = 64u * 1024u * 1024u, SIZE_128M = 128u * 1024u * 1024u,
           SIZE_256M = 256u * 1024u * 1024u };
    probe_large_code_memory(SIZE_64M);
    probe_large_code_memory(SIZE_128M);
    probe_large_code_memory(SIZE_256M);
    probe_sixty_four_mib_multi(10);
    emit_debug_line("SIMS2_CM_PROBE_R3_DONE");
}

static int maybe_run_debug_cm_probe(void)
{
    struct launcher_config cfg;
    if (!load_debug_ini(&cfg) || !cfg.cm_probe)
        return 0;
    enum { SIZE_64M = 64u * 1024u * 1024u };
    uint8_t *buf = aligned_alloc(0x1000, SIZE_64M);
    if (!buf) {
        emit_debug_line("SIMS2_CM_PROBE alloc_failed size=0x4000000");
        return 1;
    }
    memset(buf, 0, SIZE_64M);
    run_cm_probe_r2(buf);
    free(buf);
    run_cm_probe_r3();
    return 1;
}


int main(void)
{
    static const struct milestone_sink sink = {emit_debug_line};
#ifndef SIMS2_BUILD_SHA
#define SIMS2_BUILD_SHA "unknown"
#endif
#ifndef SIMS2_BUILD_DIRTY
#define SIMS2_BUILD_DIRTY 0
#endif
#ifndef SIMS2_BUILD_UTC
#define SIMS2_BUILD_UTC "unknown"
#endif

    switch_milestone_bind(&sink);
    {
        struct launcher_config early_cfg;
        launcher_config_defaults(&early_cfg);
        load_debug_ini(&early_cfg);
        launcher_open_file_log(early_cfg.log);
    }
    {
        char build_line[160];
        switch_build_id_format(build_line, sizeof build_line,
                               SIMS2_BUILD_SHA, SIMS2_BUILD_DIRTY, SIMS2_BUILD_UTC, "m3");
        emit_debug_line(build_line);
        u64 mem_total = 0, mem_used = 0, res_limit = 0;
        s64 mem_limit = 0, mem_cur = 0;
        svcGetInfo(&mem_total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
        svcGetInfo(&mem_used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
        if (R_SUCCEEDED(svcGetInfo(&res_limit, InfoType_ResourceLimit, CUR_PROCESS_HANDLE, 0))) {
            svcGetResourceLimitLimitValue(&mem_limit, (Handle)res_limit, LimitableResource_Memory);
            svcGetResourceLimitCurrentValue(&mem_cur, (Handle)res_limit, LimitableResource_Memory);
        }
        switch_mem_info_format(build_line, sizeof build_line,
                               (unsigned long long)mem_total, (unsigned long long)mem_used,
                               (unsigned long long)mem_limit, (unsigned long long)mem_cur);
        emit_debug_line(build_line);
    }
    switch_trace_bind(&sink);
    guest_mem_switch_set_observer(observe_guest_mem);
    svc_port_libnx_set_log(emit_svc_debug_only);
    switch_install_exception_hook();
    if (maybe_run_debug_tone() || maybe_run_debug_cm_probe()) {
        launcher_close_file_log();
        return 0;
    }
    struct launcher_config config;
    if (!launcher_startup(&config))
        return 1;
    switch_frame_stats_enable(config.frame_stats);
    launcher_apply_initial_settings(&config);
    switch_thread_profile_start();
    launcher_start_modes(&config);
    int archive = config.data == LAUNCHER_ZIP ? open(M3_GAME_ZIP, O_RDONLY) : -1;
    if (config.data == LAUNCHER_ZIP && archive < 0) {
        emit_debug_line("SIMS2_SWITCH_STARTUP_BLOCKED reason=zip_reopen");
        return 1;
    }
    switch_zip_env_prepare(archive, M3_GAME_ZIP_INDEX, emit_debug_line);
    emit_debug_line("SIMS2_SWITCH_LAUNCHER_OK");
    switch_thread_profile_name_next("input");   /* the pump is the only thread this call makes */
    bool input_started = switch_game_input_start(&config);
    switch_thread_profile_name_next(NULL);
    if (!input_started)
        return 1;
    struct m3_boot_deps deps = {emit_debug_line, bind_memory, start_game_thread, void_game_main, run_heartbeat};
    m3_boot_run(&deps);
    switch_game_input_stop();
    launcher_close_file_log();
    return 0;
}
