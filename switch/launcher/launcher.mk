EXTRA_SOURCES += launcher/ini_parse.c launcher/ini_values.c launcher/mode_profile.c launcher/gfx_options.c launcher/gfx_presets.c launcher/gfx_ini.c launcher/files_check.c \
                 launcher/edition_files.c launcher/preflight.c launcher/status_report.c launcher/startup_libnx.c \
                 launcher/apply_settings_libnx.c launcher/live_profile_libnx.c host/file_system_posix.c host/sha256.c
APP_CFLAGS += -Ilauncher -Iapp -Ihost -I../android/launcher/native -std=gnu11

$(OBJECT_DIR)/%.o: launcher/%.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) -MMD -MP $(CFLAGS) -c $< -o $@
