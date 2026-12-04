/* Switch runtime: hand the stored game ZIP to zip_files.c the way the Android launcher does (spike). */
#ifndef SWITCH_ZIP_ENV_H
#define SWITCH_ZIP_ENV_H

/* With fd >= 0 sets PORT_MOUNT_GAME=index and PORT_MOUNT_FD_GAME=fd and returns 1; with fd < 0 the game
 * stays a plain folder and returns 0. emit_line receives one SIMS2_SWITCH_ZIP line either way. */
int switch_zip_env_prepare(int fd, const char *index, void (*emit_line)(const char *line));

#endif
