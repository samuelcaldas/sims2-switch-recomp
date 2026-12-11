#include "gfx_live.h"
#include <stdio.h>
#include <string.h>

#define GFX_RETRY_NS 1000000000ull
#define GFX_CHANGE_CAPACITY 1200

struct apply_stats {
    unsigned same, unknown, changed;
    size_t used;
    char changes[GFX_CHANGE_CAPACITY];
};

static void log_line(const struct gfx_port *port, const char *line)
{
    if (port && port->log) port->log(port->context, line);
}

static bool remember_unknown(struct gfx_live *state, const char *name)
{
    for (unsigned i = 0; i < state->unknown_count; ++i)
        if (!strcmp(state->unknown_names[i], name)) return true;
    if (state->unknown_count == GFX_LIVE_UNKNOWN_LIMIT) return true;
    snprintf(state->unknown_names[state->unknown_count++], GFX_LIVE_NAME_CAPACITY, "%s", name);
    return false;
}

static void log_unknown(struct gfx_live *state, const struct gfx_port *port, const char *name)
{
    char line[160];
    if (remember_unknown(state, name)) return;
    snprintf(line, sizeof line, "SIMS2_SWITCH_GFX unknown option=%s", name);
    log_line(port, line);
}

static bool begin_manager(struct gfx_live *state, uint64_t now_ns, const struct gfx_port *port)
{
    if (state->retry_attempted && (now_ns < state->last_attempt_ns || now_ns - state->last_attempt_ns < GFX_RETRY_NS))
        return false;
    state->retry_attempted = true;
    state->last_attempt_ns = now_ns;
    if (port && port->begin && port->begin(port->context)) { state->waiting_logged = false; return true; }
    if (!state->waiting_logged) log_line(port, "SIMS2_SWITCH_GFX waiting reason=manager");
    state->waiting_logged = true;
    return false;
}

static void append_change(struct apply_stats *stats, const struct gfx_wanted *wanted, uint32_t before)
{
    size_t left = sizeof stats->changes - stats->used;
    int written = snprintf(stats->changes + stats->used, left, "%s%s:%u>%u",
                           stats->used ? "," : "", wanted->name, before, wanted->value);
    if (written > 0) stats->used += (size_t)written < left ? (size_t)written : left - 1;
}

static void inspect_option(struct gfx_live *state, const struct gfx_port *port, unsigned index,
                           uint32_t *before, bool *changed, struct apply_stats *stats)
{
    const struct gfx_wanted *wanted = &state->request.wanted[index];
    uint32_t actual;
    if (!port->get || !port->get(port->context, wanted->name, &actual)) {
        ++stats->unknown; log_unknown(state, port, wanted->name); return;
    }
    if (actual == wanted->value) { ++stats->same; return; }
    *before = actual; *changed = true; ++stats->changed;
    if (port->set) port->set(port->context, wanted->name, wanted->value);
    append_change(stats, wanted, actual);
}

static void collect_changes(struct gfx_live *state, const struct gfx_port *port, uint32_t *before,
                            bool *changed, struct apply_stats *stats)
{
    for (unsigned i = 0; i < state->request.count; ++i)
        inspect_option(state, port, i, &before[i], &changed[i], stats);
}

static void verify_changes(struct gfx_live *state, const struct gfx_port *port, const bool *changed,
                           char *verify, size_t capacity)
{
    snprintf(verify, capacity, "ok");
    for (unsigned i = 0; i < state->request.count; ++i) {
        uint32_t actual;
        const struct gfx_wanted *wanted = &state->request.wanted[i];
        if (!changed[i]) continue;
        if (!port->get || !port->get(port->context, wanted->name, &actual)) {
            snprintf(verify, capacity, "mismatch:%s(want %u got unknown)", wanted->name, wanted->value); return;
        }
        if (actual != wanted->value) {
            snprintf(verify, capacity, "mismatch:%s(want %u got %u)", wanted->name, wanted->value, actual); return;
        }
    }
}

static void log_applied(const struct gfx_live *state, const struct gfx_port *port,
                        const struct apply_stats *stats, const char *verify)
{
    char line[1600];
    snprintf(line, sizeof line,
        "SIMS2_SWITCH_GFX applied mode=%s source=%s changed=%s same=%u unknown=%u verify=%s",
        state->request.mode ? state->request.mode : "unknown", state->request.source ? state->request.source : "unknown",
        stats->changed ? stats->changes : "none", stats->same, stats->unknown, verify);
    log_line(port, line);
}

static void apply_request(struct gfx_live *state, const struct gfx_port *port)
{
    uint32_t before[GFX_LIVE_OPTION_LIMIT] = {0};
    bool changed[GFX_LIVE_OPTION_LIMIT] = {0};
    struct apply_stats stats = {0};
    char verify[192];
    collect_changes(state, port, before, changed, &stats);
    if (stats.changed && port->commit) port->commit(port->context);
    verify_changes(state, port, changed, verify, sizeof verify);
    if (port->end) port->end(port->context);
    log_applied(state, port, &stats, verify);
}

static void drop_request(struct gfx_live *state, const struct gfx_port *port)
{
    char line[160];
    snprintf(line, sizeof line, "SIMS2_SWITCH_GFX dropped source=%s reason=graphics_live=false",
             state->request.source ? state->request.source : "unknown");
    log_line(port, line); state->pending = false;
}

void gfx_live_init(struct gfx_live *state, bool live_changes)
{
    *state = (struct gfx_live){.live_changes = live_changes};
}

void gfx_live_request(struct gfx_live *state, const struct gfx_request *request)
{
    if (!state || !request) return;
    state->request = *request;
    if (state->request.count > GFX_LIVE_OPTION_LIMIT) state->request.count = GFX_LIVE_OPTION_LIMIT;
    state->pending = true;
}

void gfx_live_tick(struct gfx_live *state, bool game_ready, uint64_t now_ns, const struct gfx_port *port)
{
    if (game_ready) state->ready = true;
    if (!state->pending || !state->request.count) { state->pending = false; return; }
    if (!state->live_changes && (!state->request.source || strcmp(state->request.source, "boot"))) {
        drop_request(state, port); return;
    }
    if (!state->ready || !begin_manager(state, now_ns, port)) return;
    apply_request(state, port);
    state->pending = false; state->retry_attempted = false; state->waiting_logged = false;
}

bool gfx_flip_due(uint64_t *last_ns, uint64_t now_ns, unsigned seconds)
{
    if (!last_ns || !seconds) return false;
    if (!*last_ns) { *last_ns = now_ns ? now_ns + 1 : UINT64_MAX; return false; }
    uint64_t start = *last_ns == UINT64_MAX ? 0 : *last_ns - 1;
    if (now_ns < start || now_ns - start < (uint64_t)seconds * GFX_RETRY_NS) return false;
    *last_ns = now_ns ? now_ns + 1 : UINT64_MAX;
    return true;
}
