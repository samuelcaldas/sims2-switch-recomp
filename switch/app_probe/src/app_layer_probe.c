/* App-layer probe NRO (EMULATOR-ONLY evidence, not the game).
 *
 * Runs the Java-port layers and the host adapters on the Switch target: real libnx HID read,
 * real libnx clock and random source, real SD-card files through file_system_posix, SHA-256,
 * and the scripted touch/pad scenarios against a counting runtime port. Prints
 * SIMS2_SWITCH_APP_LAYER_OK <checksum> only after every stage passed, otherwise
 * SIMS2_SWITCH_APP_LAYER_FAIL <stage>. Markers go to the console and svcOutputDebugString.
 */
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <switch.h>

#include "file_system_posix.h"
#include "hid_snapshot.h"
#include "platform_services.h"
#include "scenarios.h"
#include "sha256.h"
#include "uuid_source.h"

#define SD_ROOT "sdmc:/switch/sims2_app_probe"
#define SD_PARENT "sdmc:/switch"

static void emit_line(const char *line)
{
    printf("%s\n", line);
    fflush(stdout);
    svcOutputDebugString(line, strlen(line));
}

static void emit_stage(const char *stage, int passed)
{
    char line[96];
    snprintf(line, sizeof line, "SIMS2_SWITCH_APP_STAGE %s %s", stage, passed ? "ok" : "FAILED");
    emit_line(line);
}

static int stage_hid(void)
{
    struct hid_snapshot snapshot;
    struct input_frame frame;
    char line[96];
    hid_libnx_read(&snapshot);
    snprintf(line, sizeof line, "SIMS2_SWITCH_APP_HID buttons=0x%llx touches=%u",
             (unsigned long long)snapshot.button_bits, (unsigned)snapshot.touch_count);
    emit_line(line);
    return hid_snapshot_to_frame(&snapshot, 0, INPUT_MODE_HANDHELD, &frame) == INPUT_FRAME_OK;
}

static int stage_sha_uuid(void)
{
    struct sha256_state state;
    uint8_t digest[SHA256_DIGEST_BYTES], random_bytes[UUID_RANDOM_BYTES];
    char hex[SHA256_HEX_BYTES], uuid[UUID_TEXT_BYTES];
    struct random_source random = random_source_platform();
    sha256_init(&state);
    sha256_update(&state, "abc", 3);
    sha256_final(&state, digest);
    sha256_to_hex(digest, hex);
    if (strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") != 0)
        return 0;
    if (!random.fill(random.user, random_bytes, sizeof random_bytes))
        return 0;
    uuid_format_v4(random_bytes, uuid);
    return strlen(uuid) == 36 && uuid[14] == '4';
}

static int stage_clock(void)
{
    struct monotonic_clock clock = monotonic_clock_platform();
    uint64_t first = clock.now_ms(clock.user);
    svcSleepThread(20 * 1000000ll);
    return clock.now_ms(clock.user) >= first + 10;
}

static int files_step(const char *step, int passed)
{
    char line[96];
    if (!passed) {
        snprintf(line, sizeof line, "SIMS2_SWITCH_APP_FILES_FAILED_AT %s", step);
        emit_line(line);
    }
    return passed;
}

static int stage_files(void)
{
    struct file_system_posix state;
    struct file_system files;
    char out[16] = "";
    size_t length = 0;
    mkdir(SD_PARENT, 0777);
    if (!files_step("init", file_system_posix_init(&state, SD_ROOT)))
        return 0;
    files = file_system_posix_table(&state);
    if (!files_step("mkdir", files.make_directories(files.user, "work/inner") == FILE_OK))
        return 0;
    if (!files_step("write", files.write_atomic(files.user, "work/inner/a.txt", "probe", 5) == FILE_OK))
        return 0;
    if (!files_step("read", files.read_file(files.user, "work/inner/a.txt", out, sizeof out, &length) == FILE_OK
                                && length == 5))
        return 0;
    files.remove_file(files.user, "work/inner/a.txt");
    files.remove_file(files.user, "work/inner");
    files.remove_file(files.user, "work");
    return files_step("content", strcmp(out, "probe") == 0);
}

static int stage_scenarios(uint32_t *checksum)
{
    struct scenario_counts tap, docked, camera;
    int failures = scenario_touch_tap(&tap) + scenario_docked_pointer(&docked) + scenario_pad_camera(&camera);
    *checksum = scenario_checksum(&tap, &docked, &camera);
    return failures == 0;
}

static int run_stages(uint32_t *checksum)
{
    static const struct { const char *name; int (*run)(void); } STAGES[] = {
        {"hid", stage_hid}, {"sha_uuid", stage_sha_uuid}, {"clock", stage_clock}, {"files", stage_files}};
    for (unsigned index = 0; index < sizeof STAGES / sizeof STAGES[0]; ++index) {
        int passed = STAGES[index].run();
        emit_stage(STAGES[index].name, passed);
        if (!passed)
            return index + 1;
    }
    emit_stage("scenarios", stage_scenarios(checksum));
    return 0;
}

int main(void)
{
    uint32_t checksum = 0;
    char line[96];
    int failed_stage;
    consoleInit(NULL);
    emit_line("SIMS2_SWITCH_APP_LAYER_START");
    failed_stage = run_stages(&checksum);
    if (failed_stage != 0)
        snprintf(line, sizeof line, "SIMS2_SWITCH_APP_LAYER_FAIL stage=%d", failed_stage);
    else
        snprintf(line, sizeof line, "SIMS2_SWITCH_APP_LAYER_OK %08x", (unsigned)checksum);
    emit_line(line);
    while (appletMainLoop())
        consoleUpdate(NULL);
    consoleExit(NULL);
    return 0;
}
