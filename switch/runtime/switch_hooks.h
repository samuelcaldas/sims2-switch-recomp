/* Switch-only hooks called from the guarded blocks in android/host (core.c, main.c).
 * Declared here, defined in switch/runtime (Task 12). Spike, not playable. */
#ifndef SWITCH_HOOKS_H
#define SWITCH_HOOKS_H

#include <stdint.h>
#include "../host/gfx_live.h"

/* Forward one formatted void_log line to the debug output (budgeted, line matching still runs). */
void switch_log_line(const char *line);

/* Marker "SIMS2_SWITCH_HOST_STAGE <name>" before a void_game_main step. */
void switch_milestone_stage(const char *name);

/* Marker "SIMS2_SWITCH_GUEST_ENTRY <va>"; called immediately before void_call_guest(entry). */
void switch_milestone_entry(uint32_t va);

/* Marker "SIMS2_SWITCH_IMPORT <dll!name>" for the first distinct import thunks called after entry. */
void switch_milestone_import(const char *key);

/* The first terminal event prints "SIMS2_SWITCH_STOP <reason> <detail>"; returns 1 for it, 0 afterwards. */
int switch_milestone_stop(const char *reason, const char *detail);

/* First present marker, then bounded frame milestones; returns 1 the first time only. */
int switch_milestone_first_present(void);
void switch_milestone_present_fail(uint32_t frame);

/* Publish g_void_guest_base into g_mem_base; call after the window is bound and before guest code runs. */
void void_switch_publish_guest_base(void);

/* Best effort fault hook for the guest thread (delivery in Ryujinx UNVERIFIED). */
void switch_install_exception_hook(void);

/* Bring-up trace line "SIMS2_SWITCH_TRACE <point> <detail>" plus progress record (switch_trace.h). */
void switch_trace(const char *point, const char *format, ...) __attribute__((format(printf, 2, 3)));

/* Traces the Horizon memory state (type, attr, perm) of the page holding address under label. */
void switch_trace_query(const char *label, const void *address);

/* Consume the last operation-mode event on the game owner thread. */
int switch_take_display_profile(int *scale, int *cap, int *render);
int switch_take_graphics_profile(struct gfx_request *request);
void switch_request_graphics_flip(int mode);

/* Raw Horizon Result of the last failed libnx fs call (fsdevGetLastResult); E13 diagnostics only. */
uint32_t switch_fs_last_result(void);

/* Creates host_path (sdmc:/...) with fsFsCreateFile, removes it again on success, returns the raw Result. */
uint32_t switch_fs_probe_create(const char *host_path);
uint32_t switch_fs_probe_create_existing(const char *host_path);

/* E16: emulator-only guest memory stress; does nothing unless <data_root>/mem_stress exists (switch/host/mem_stress.h). */
void switch_mem_stress(const char *data_root);
#endif
