#ifndef SWITCH_HOST_GFX_LIVE_H
#define SWITCH_HOST_GFX_LIVE_H

#include <stdbool.h>
#include <stdint.h>

#define GFX_LIVE_OPTION_LIMIT 16
#define GFX_LIVE_UNKNOWN_LIMIT 16
#define GFX_LIVE_NAME_CAPACITY 96

struct gfx_wanted { const char *name; uint32_t value; };
struct gfx_request {
    const char *mode;
    const char *source;
    unsigned count;
    struct gfx_wanted wanted[GFX_LIVE_OPTION_LIMIT];
};
struct gfx_port {
    void *context;
    bool (*begin)(void *);
    bool (*get)(void *, const char *, uint32_t *);
    void (*set)(void *, const char *, uint32_t);
    void (*commit)(void *);
    void (*end)(void *);
    void (*log)(void *, const char *);
};
struct gfx_live {
    bool live_changes, ready, pending, retry_attempted, waiting_logged;
    uint64_t last_attempt_ns;
    struct gfx_request request;
    unsigned unknown_count;
    char unknown_names[GFX_LIVE_UNKNOWN_LIMIT][GFX_LIVE_NAME_CAPACITY];
};

void gfx_live_init(struct gfx_live *state, bool live_changes);
void gfx_live_request(struct gfx_live *state, const struct gfx_request *request);
void gfx_live_tick(struct gfx_live *state, bool game_ready, uint64_t now_ns, const struct gfx_port *port);
bool gfx_flip_due(uint64_t *last_ns, uint64_t now_ns, unsigned seconds);

#endif
