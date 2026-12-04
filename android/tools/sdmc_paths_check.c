/* Host test for the Switch M3 path layout: the host code runs unchanged on a directory literally named
 * "sdmc:" in the current directory, so "sdmc:/switch/sims2/..." resolves on Linux the way it does on
 * Horizon. Run it in a temporary cwd that holds sdmc:/switch/sims2/{game/EP9/TSBin,userdata,images}
 * (tools/check_switch_m3_paths.py builds it). */
#define _GNU_SOURCE
#include "host.h"
#include "sims2_settings.h"
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define GAME "sdmc:/switch/sims2/game"
#define DATA "sdmc:/switch/sims2/userdata"
#define IMAGES "sdmc:/switch/sims2/images"
#define MAX_ENTRIES 4096
#define ENTRY_CAPACITY 512

static int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition); failures++; } } while (0)

typedef struct { char path[MAX_ENTRIES][ENTRY_CAPACITY]; int count; } tree_listing;

static void list_tree(const char *directory, tree_listing *listing)
{
    DIR *handle = opendir(directory);
    if (!handle) return;
    struct dirent *entry;
    while ((entry = readdir(handle))) {
        if (entry->d_name[0] == '.' && (!entry->d_name[1] || (entry->d_name[1] == '.' && !entry->d_name[2]))) continue;
        char full[ENTRY_CAPACITY];
        snprintf(full, sizeof full, "%s/%s", directory, entry->d_name);
        if (listing->count < MAX_ENTRIES) snprintf(listing->path[listing->count++], ENTRY_CAPACITY, "%s", full);
        struct stat info;
        if (!lstat(full, &info) && S_ISDIR(info.st_mode)) list_tree(full, listing);
    }
    closedir(handle);
}

static int listed(const tree_listing *listing, const char *path)
{
    for (int i = 0; i < listing->count; ++i)
        if (!strcmp(listing->path[i], path)) return 1;
    return 0;
}

static int starts_with(const char *text, const char *prefix) { return !strncmp(text, prefix, strlen(prefix)); }

static void check_new_files_stay_under_userdata(const tree_listing *before, const tree_listing *after)
{
    for (int i = 0; i < after->count; ++i) {
        if (listed(before, after->path[i])) continue;
        if (!starts_with(after->path[i], "sdmc:/switch/sims2/userdata/")) printf("outside userdata: %s\n", after->path[i]);
        CHECK(starts_with(after->path[i], "sdmc:/switch/sims2/userdata/"));
    }
}

static void check_game_read(void)
{
    char *host = void_path_to_host("C:\\Games\\The Sims 2 Legacy\\EP9\\TSBin\\Sims2EP9.exe");
    CHECK(host != NULL);
    if (!host) return;
    CHECK(!strcmp(host, "sdmc:/switch/sims2/game/EP9/TSBin/Sims2EP9.exe"));
    char bytes[8] = {0};
    FILE *file = fopen(host, "rb");
    CHECK(file != NULL);
    if (file) { CHECK(fread(bytes, 1, 4, file) == 4); fclose(file); }
    CHECK(!memcmp(bytes, "MZ!\n", 4));
    free(host);
}

static void check_colon_is_not_a_drive(void)
{
    struct stat info;
    CHECK(!stat(GAME "/EP9/TSBin", &info) && S_ISDIR(info.st_mode));
    CHECK(!access(GAME "/EP9/TSBin/Sims2EP9.exe", F_OK));
    DIR *handle = opendir(GAME "/EP9/TSBin");
    CHECK(handle != NULL);
    int seen = 0;
    struct dirent *entry;
    while (handle && (entry = readdir(handle))) seen += !strcmp(entry->d_name, "Sims2EP9.exe");
    if (handle) closedir(handle);
    CHECK(seen == 1);
    char joined[1100];
    snprintf(joined, sizeof joined, "%s/%s", GAME, "EP9/TSBin/ijl15.dll");
    CHECK(!access(joined, F_OK));
}

static void check_registry_and_settings(void)
{
    void_registry_init(DATA);
    void_reg_set_dword("HKCU\\Software\\Sims2M3Check", "Value", 7);
    void_registry_flush();
    struct stat info;
    CHECK(!stat(DATA "/registry.txt", &info) && info.st_size > 0);
    s2_settings_init(DATA, 1280, 720);
}

/* void_files_init keeps its mount table in statics and is meant to run once, so the failing case runs in a
 * child that is forked before the parent's own init. */
static void check_missing_game_directory(void)
{
    pid_t child = fork();
    if (!child) _exit(void_files_init("sdmc:/switch/sims2/absent", DATA) == 0 ? 0 : 1);
    int status = 0;
    CHECK(child > 0 && waitpid(child, &status, 0) == child);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    struct stat info;
    CHECK(stat("sdmc:/switch/sims2/absent", &info) != 0);
}

int main(void)
{
    tree_listing before = {0}, after = {0};
    check_missing_game_directory();
    list_tree("sdmc:", &before);
    CHECK(before.count > 0);
    void_log_open(DATA "/sims2.log");
    CHECK(void_files_init(GAME, DATA) == 1);
    void_files_overlay(IMAGES "/overlay");
    check_game_read();
    check_colon_is_not_a_drive();
    check_registry_and_settings();
    void_log("[check] path layout");
    void_log_flush();
    struct stat info;
    CHECK(!stat(DATA "/sims2.log", &info) && info.st_size > 0);
    list_tree("sdmc:", &after);
    check_new_files_stay_under_userdata(&before, &after);
    if (failures) return 1;
    puts("sdmc paths OK");
    return 0;
}
