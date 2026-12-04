/* Host test for switch/runtime/switch_zip_env.c: the game ZIP is handed to zip_files.c through the
 * launcher's environment (PORT_MOUNT_GAME index path, PORT_MOUNT_FD_GAME descriptor). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "switch_zip_env.h"

static int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition); failures++; } } while (0)

static char line[256];
static void record(const char *text) { snprintf(line, sizeof line, "%s", text); }

int main(void)
{
    unsetenv("PORT_MOUNT_GAME");
    unsetenv("PORT_MOUNT_FD_GAME");
    CHECK(switch_zip_env_prepare(-1, "sdmc:/x/game.zmi", record) == 0);
    CHECK(getenv("PORT_MOUNT_GAME") == NULL && getenv("PORT_MOUNT_FD_GAME") == NULL);
    CHECK(strcmp(line, "SIMS2_SWITCH_ZIP absent (plain game folder)") == 0);
    CHECK(switch_zip_env_prepare(7, "sdmc:/x/game.zmi", record) == 1);
    CHECK(getenv("PORT_MOUNT_GAME") && strcmp(getenv("PORT_MOUNT_GAME"), "sdmc:/x/game.zmi") == 0);
    CHECK(getenv("PORT_MOUNT_FD_GAME") && strcmp(getenv("PORT_MOUNT_FD_GAME"), "7") == 0);
    CHECK(strcmp(line, "SIMS2_SWITCH_ZIP fd=7 index=sdmc:/x/game.zmi") == 0);
    puts(failures ? "switch zip env check FAILED" : "switch zip env check OK");
    return failures != 0;
}
