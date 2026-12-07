/* desktop_feed: raw USB mouse and keyboard read to the input session. See desktop_feed.h. */
#include "desktop_feed.h"

/* Log each source once, the first time it produced an event (mouse before keyboard). */
static void log_first_use(struct desktop_feed *feed, unsigned sources, void (*log_line)(const char *line))
{
    unsigned fresh = sources & ~feed->logged_sources;
    feed->logged_sources |= sources;
    if ((fresh & DESKTOP_SOURCE_MOUSE) != 0)
        log_line(DESKTOP_FEED_FIRST_MOUSE);
    if ((fresh & DESKTOP_SOURCE_KEYBOARD) != 0)
        log_line(DESKTOP_FEED_FIRST_KEYBOARD);
}

void desktop_feed_run(struct desktop_feed *feed, const struct hid_desktop_snapshot *snapshot,
                      struct input_session *session, void (*log_line)(const char *line))
{
    struct desktop_frame frame;
    hid_desktop_to_frame(&feed->tracker, snapshot, &frame);
    feed->last_sources = input_session_update_desktop(session, &frame);
    log_first_use(feed, feed->last_sources, log_line);
}

void desktop_feed_tick(struct desktop_feed *feed, void (*read)(struct hid_desktop_snapshot *snapshot),
                       struct input_session *session, void (*log_line)(const char *line))
{
    struct hid_desktop_snapshot snapshot;
    read(&snapshot);
    desktop_feed_run(feed, &snapshot, session, log_line);
}
