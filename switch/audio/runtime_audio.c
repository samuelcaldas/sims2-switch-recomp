#include "host.h"
#include "audout_sink.h"
#include "null_sink.h"
#include "stall_watchdog.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>

enum { GUEST_BLOCK = 16, GUEST_TARGET_FRAMES = 1024, POLL_NS = 2000000, AUDIO_CALL_LOG_LIMIT = 16 };
static struct audio_device_sink device;
static struct audio_null_sink null_sink;
static struct audio_stall_watchdog watchdog;
static struct audio_mixer mixer;
static uint32_t stage_address, reserved_frames;
static uint64_t device_frames;
static bool output_reported;
static _Atomic unsigned audio_call_count;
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

static void report_call(const char *function, uint64_t first, uint64_t second, uint64_t third)
{
    char message[128];
    unsigned count = atomic_fetch_add(&audio_call_count, 1) + 1;
    if (count > AUDIO_CALL_LOG_LIMIT) return;
    if (!strcmp(function, "open")) {
        snprintf(message, sizeof message,
                 "SIMS2_SWITCH_AUDIO_CALL n=%u fn=open min_rate=%llu max_rate=%llu sample_rate=%llu channels=2 format=s16 buffer_frames=%u",
                 count, (unsigned long long)first, (unsigned long long)second,
                 (unsigned long long)third, OUTPUT_FRAMES);
        svcOutputDebugString(message, strlen(message));
        return;
    }
    snprintf(message, sizeof message,
             "SIMS2_SWITCH_AUDIO_CALL n=%u fn=%s a=%llu b=%llu c=%llu", count, function,
             (unsigned long long)first, (unsigned long long)second, (unsigned long long)third);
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
    bool held = device.queued;
    Result result = device.opened ? audio_device_poll(&device) : 0;
    if (R_FAILED(result))
        fallback(result);
    if (held && !device.queued)
        audio_stall_released(&watchdog);
    /* audout holding its buffer stops SND's clock silently: give the guest the null sink instead. */
    if (device.queued && audio_stall_expired(&watchdog, now))
        fallback(MAKERESULT(Module_Libnx, LibnxError_TimedOut));
    if (!source()->queued || device.queued || !audio_null_ready(&null_sink, now))
        return;
    audio_mix(&mixer, device.samples, OUTPUT_FRAMES);
    if (device.opened) {
        result = audio_device_submit(&device);
        if (R_SUCCEEDED(result)) {
            audio_stall_submitted(&watchdog, now);
            device_frames += OUTPUT_FRAMES;
            if (!output_reported || audio_progress_due(device_frames)) report("audout", 0, device_frames);
            output_reported = true;
            return;
        }
        fallback(result);
    }
    audio_null_submit(&null_sink, OUTPUT_FRAMES, now);
}

void void_audio_log_start(void) {}
uint64_t void_audio_pause_state(void) { return 0; }
void void_audio_producer_stopped(void)
{
    report_call("producer_stopped", 0, 0, 0);
    void_audio_wake();
}

void void_audio_blocked_by(uint32_t owner, uint64_t elapsed)
{
    report_call("blocked_by", owner, elapsed, 0);
}

uint32_t void_audio_open(uint32_t min_rate, uint32_t max_rate)
{
    if (min_rate > max_rate || !max_rate)
        void_fatal("Switch audio invalid sample rate interval");
    if (!stage_address)
        stage_address = void_galloc(AUDIO_RING_FRAMES * AUDIO_CHANNELS * sizeof(int16_t));
    if (!stage_address)
        void_fatal("Switch audio guest allocation failed");
    uint32_t rate = AUDIO_RATE < min_rate ? min_rate : AUDIO_RATE > max_rate ? max_rate : AUDIO_RATE;
    report_call("open", min_rate, max_rate, rate);
    mutexLock(&audio_lock);
    audio_device_close(&device);
    null_sink = (struct audio_null_sink){0};
    watchdog = (struct audio_stall_watchdog){0};
    device_frames = 0;
    output_reported = false;
    reserved_frames = 0;
    if (!audio_source_open(source(), rate, 100))
        void_fatal("Switch audio unsupported guest sample rate");
    /* [debug] audio = false (S2_AUDIO_OUTPUT=0): leave audout closed; service() then paces the guest with the
     * null sink, as the Android builds without a device do. */
    const char *output = getenv("S2_AUDIO_OUTPUT");
    Result result = 0;
    if (output && !strcmp(output, "0"))
        report("null-forced", 0, 0);
    else if (R_FAILED(result = audio_device_open(&device)))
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
    uint32_t queued = source()->queued;
    audio_device_close(&device);
    source()->rate = 0;
    source()->queued = 0;
    reserved_frames = 0;
    if (null_sink.frames)
        report("null", 0, null_sink.frames);
    condvarWakeAll(&audio_changed);
    mutexUnlock(&audio_lock);
    report_call("close", queued, 0, 0);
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
    report_call("wait", timeout_ms, needed, 0);
    return needed;
}

uint32_t void_audio_want(void)
{
    mutexLock(&audio_lock);
    uint32_t frames = wanted();
    mutexUnlock(&audio_lock);
    report_call("want", frames, 0, 0);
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
    report_call("region", *guest, frames, reserved);
    return reserved;
}

void void_audio_commit(uint32_t frames)
{
    mutexLock(&audio_lock);
    if (source()->rate && reserved_frames && frames <= reserved_frames && !(frames % GUEST_BLOCK))
        audio_source_write(source(), GPTR(stage_address), frames);
    reserved_frames = 0;
    mutexUnlock(&audio_lock);
    report_call("commit", frames, 0, 0);
}

uint32_t void_audio_pending_ms(void)
{
    mutexLock(&audio_lock);
    uint32_t pending = source()->rate ? source()->queued * 1000 / source()->rate : 0;
    if (source()->rate && (device.queued || !audio_null_ready(&null_sink, void_monotonic_ns())))
        pending += (OUTPUT_FRAMES * 1000 + AUDIO_RATE - 1) / AUDIO_RATE;
    mutexUnlock(&audio_lock);
    report_call("pending_ms", pending, 0, 0);
    return pending;
}
