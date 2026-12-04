#include "host.h"
#include "audout_sink.h"
#include "null_sink.h"
#include <stdio.h>
#include <string.h>

enum { GUEST_BLOCK = 16, GUEST_TARGET_FRAMES = 1024, POLL_NS = 2000000 };
static struct audio_device_sink device;
static struct audio_null_sink null_sink;
static struct audio_mixer mixer;
static uint32_t stage_address, reserved_frames;
static Mutex audio_lock;
static CondVar audio_changed;

static struct audio_source *source(void) { return &mixer.sources[0]; }

static void report(const char *sink, Result result, uint64_t frames)
{
    char message[128];
    snprintf(message, sizeof message, "SIMS2_SWITCH_AUDIO sink=%s result=0x%x frames=%llu",
             sink, result, (unsigned long long)frames);
    svcOutputDebugString(message, strlen(message));
}

static void fallback(Result result)
{
    audio_device_close(&device);
    report("null", result, null_sink.frames);
}

static uint32_t wanted(void)
{
    if (!source()->rate || source()->queued >= GUEST_TARGET_FRAMES)
        return 0;
    unsigned room = GUEST_TARGET_FRAMES - source()->queued;
    return room - room % GUEST_BLOCK;
}

static void service(uint64_t now)
{
    Result result = device.opened ? audio_device_poll(&device) : 0;
    if (R_FAILED(result))
        fallback(result);
    if (!source()->queued || device.queued || !audio_null_ready(&null_sink, now))
        return;
    audio_mix(&mixer, device.samples, OUTPUT_FRAMES);
    if (device.opened) {
        result = audio_device_submit(&device);
        if (R_SUCCEEDED(result))
            return;
        fallback(result);
    }
    audio_null_submit(&null_sink, OUTPUT_FRAMES, now);
}

void void_audio_log_start(void) {}
uint64_t void_audio_pause_state(void) { return 0; }
void void_audio_producer_stopped(void) { void_audio_wake(); }
void void_audio_blocked_by(uint32_t owner, uint64_t elapsed) { (void)owner; (void)elapsed; }

uint32_t void_audio_open(uint32_t min_rate, uint32_t max_rate)
{
    if (min_rate > max_rate || !max_rate)
        void_fatal("Switch audio invalid sample rate interval");
    if (!stage_address)
        stage_address = void_galloc(AUDIO_RING_FRAMES * AUDIO_CHANNELS * sizeof(int16_t));
    if (!stage_address)
        void_fatal("Switch audio guest allocation failed");
    uint32_t rate = AUDIO_RATE < min_rate ? min_rate : AUDIO_RATE > max_rate ? max_rate : AUDIO_RATE;
    mutexLock(&audio_lock);
    audio_device_close(&device);
    null_sink = (struct audio_null_sink){0};
    reserved_frames = 0;
    if (!audio_source_open(source(), rate, 100))
        void_fatal("Switch audio unsupported guest sample rate");
    Result result = audio_device_open(&device);
    if (R_FAILED(result))
        fallback(result);
    else
        report("audout", 0, 0);
    condvarWakeAll(&audio_changed);
    mutexUnlock(&audio_lock);
    return rate;
}

void void_audio_close(void)
{
    mutexLock(&audio_lock);
    audio_device_close(&device);
    source()->rate = 0;
    source()->queued = 0;
    reserved_frames = 0;
    if (null_sink.frames)
        report("null", 0, null_sink.frames);
    condvarWakeAll(&audio_changed);
    mutexUnlock(&audio_lock);
}

void void_audio_wake(void)
{
    mutexLock(&audio_lock);
    condvarWakeAll(&audio_changed);
    mutexUnlock(&audio_lock);
}

int void_audio_wait(uint32_t timeout_ms)
{
    void_blocking_begin();
    uint64_t start = void_monotonic_ns(), duration = (uint64_t)timeout_ms * 1000000;
    mutexLock(&audio_lock);
    for (;;) {
        uint64_t now = void_monotonic_ns(), elapsed = now - start;
        service(now);
        if (wanted() || elapsed >= duration)
            break;
        uint64_t remaining = duration - elapsed;
        condvarWaitTimeout(&audio_changed, &audio_lock, remaining < POLL_NS ? remaining : POLL_NS);
    }
    bool needed = wanted() != 0;
    mutexUnlock(&audio_lock);
    void_blocking_end();
    return needed;
}

uint32_t void_audio_want(void)
{
    mutexLock(&audio_lock);
    uint32_t frames = wanted();
    mutexUnlock(&audio_lock);
    return frames;
}

uint32_t void_audio_region(uint32_t *guest, uint32_t frames)
{
    mutexLock(&audio_lock);
    uint32_t limit = wanted();
    reserved_frames = frames < limit ? frames : limit;
    reserved_frames -= reserved_frames % GUEST_BLOCK;
    *guest = reserved_frames ? stage_address : 0;
    uint32_t reserved = reserved_frames;
    mutexUnlock(&audio_lock);
    return reserved;
}

void void_audio_commit(uint32_t frames)
{
    mutexLock(&audio_lock);
    if (source()->rate && reserved_frames && frames <= reserved_frames && !(frames % GUEST_BLOCK))
        audio_source_write(source(), GPTR(stage_address), frames);
    reserved_frames = 0;
    mutexUnlock(&audio_lock);
}

uint32_t void_audio_pending_ms(void)
{
    mutexLock(&audio_lock);
    uint32_t pending = source()->rate ? source()->queued * 1000 / source()->rate : 0;
    if (source()->rate && (device.queued || !audio_null_ready(&null_sink, void_monotonic_ns())))
        pending += (OUTPUT_FRAMES * 1000 + AUDIO_RATE - 1) / AUDIO_RATE;
    mutexUnlock(&audio_lock);
    return pending;
}
