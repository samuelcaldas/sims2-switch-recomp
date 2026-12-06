# Switch replacement for android/host/audio.c. Include only in a runtime build
# with the guest host ABI, or in the standalone ABI probe.
EXTRA_SOURCES += audio/mixer.c audio/runtime_audio.c audio/audout_sink.c audio/null_sink.c audio/stall_watchdog.c audio/tone_440.c
APP_CFLAGS += -Iaudio -I../android/host -DVOID_GUEST_BASE_RUNTIME -std=gnu11
