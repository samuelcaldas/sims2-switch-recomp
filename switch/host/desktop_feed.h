/* desktop_feed: one raw USB mouse and keyboard read into the input session, with the first use of each
 * device logged once.
 *
 * Purpose: game_input.c reads libnx (hid_libnx_read_desktop) and hands the raw snapshot here on every
 * pump tick. The feed converts it (hid_desktop_to_frame, which remembers the mouse samples already
 * used), gives the frame to input_session_update_desktop, and reports the first event each device
 * produced as one line, through the caller's logger: "SIMS2_SWITCH_INPUT first=mouse" and
 * "SIMS2_SWITCH_INPUT first=keyboard". "First use" is the first event sent to the game, not the
 * moment the device is seen connected. No libnx; host-tested with a fake logger.
 * Not thread-safe: call it only from the input pump thread.
 */
#ifndef SWITCH_HOST_DESKTOP_FEED_H
#define SWITCH_HOST_DESKTOP_FEED_H

#include "hid_snapshot.h"
#include "input_session.h"

#define DESKTOP_FEED_FIRST_MOUSE "SIMS2_SWITCH_INPUT first=mouse"
#define DESKTOP_FEED_FIRST_KEYBOARD "SIMS2_SWITCH_INPUT first=keyboard"

struct desktop_feed {
    struct hid_desktop_tracker tracker;
    unsigned logged_sources; /* desktop_source bits already logged */
    unsigned last_sources;   /* desktop_source bits that produced an event in the latest run */
};

/* Zero-initialise `feed` before the first call. `log_line` receives a NUL-terminated line. */
void desktop_feed_run(struct desktop_feed *feed, const struct hid_desktop_snapshot *snapshot,
                      struct input_session *session, void (*log_line)(const char *line));

/* One tick: `read` fills a fresh snapshot (hid_libnx_read_desktop on a console, a fake in tests), then
 * the feed runs it. Keeps the libnx read out of the pure code and the caller one line long. */
void desktop_feed_tick(struct desktop_feed *feed, void (*read)(struct hid_desktop_snapshot *snapshot),
                       struct input_session *session, void (*log_line)(const char *line));

#endif
