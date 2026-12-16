/* Render elapsed host time once for all voices, including packet and loop
   boundaries, on the game's calls and, while a host output plays, on the
   device's own clock between them. */
#define _GNU_SOURCE
#include "state.h"
#include "voice_source.h"
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static int running, rendering;
static unsigned session;
static uint64_t last_ns, clock_fraction;

/* The device's clock. The console's sound hardware plays between the
   game's calls; here the device renders only when it is called, and the
   game updates its sound once a frame, so a frame longer than a host
   output's lead left the host dry. While a host output plays, a thread of
   the device's own therefore takes the device's lock every tick (10 ms,
   or HALO2_PORT_SOUND_TICK_MS from 1 to 1000; 0 leaves the rendering to
   the game's calls), which renders the time since the last call, as any
   of the game's calls does first. It delivers no completion callbacks:
   those stay on the game's own thread, at its work call, which delivers
   every completion seen since its last call. A wave file or no output
   has no clock thread, so the mixer's pace there is the game's. The
   thread starts with the first host output and stays for the rest of the
   process, waiting while none plays (under Wine a process that ends while
   one of its threads is starting or ending is now and then ended with a
   fault of Wine's own; a thread that waits does not cause it). */
enum { default_tick_ms = 10, most_tick_ms = 1000 };
static pthread_mutex_t tick_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t tick_wake = PTHREAD_COND_INITIALIZER;
static unsigned tick_ms; /* 0: the thread waits */
static int tick_started;

static void *tick_thread(void *unused)
{
    (void)unused;
    pthread_mutex_lock(&tick_lock);
    for (;;) {
        while (!tick_ms)
            pthread_cond_wait(&tick_wake, &tick_lock);
        struct timespec pause = {tick_ms / 1000, (long)(tick_ms % 1000) * 1000000};
        pthread_mutex_unlock(&tick_lock);
        nanosleep(&pause, NULL);
        pthread_mutex_lock(&tick_lock);
        if (tick_ms) {
            pthread_mutex_unlock(&tick_lock);
            sound_lock();
            sound_unlock();
            pthread_mutex_lock(&tick_lock);
        }
    }
    return NULL;
}

static unsigned tick_setting(void)
{
    const char *text = getenv("HALO2_PORT_SOUND_TICK_MS");
    if (!text || !*text)
        return default_tick_ms;
    char *end;
    unsigned long ms = strtoul(text, &end, 10);
    if (*end || *text == '-')
        return default_tick_ms;
    return ms > most_tick_ms ? most_tick_ms : (unsigned)ms;
}

/* Under the device's lock, as the mixer starts or stops. */
static void set_tick(unsigned ms)
{
    pthread_mutex_lock(&tick_lock);
    if (ms && !tick_started) {
        pthread_t thread;
        tick_started = pthread_create(&thread, NULL, tick_thread, NULL) == 0;
        if (tick_started) {
#ifdef __linux__
            /* named, so a run's per-thread figures can tell it apart */
            pthread_setname_np(thread, "sound clock");
#endif
            pthread_detach(thread);
        } else {
            fputs("sound: no clock thread, rendering on the game's calls only\n", stderr);
            ms = 0;
        }
    }
    tick_ms = ms;
    pthread_cond_signal(&tick_wake);
    pthread_mutex_unlock(&tick_lock);
}

void sound_mix_start(void)
{
    static int registered;
    if (!running) {
        sound_output_open();
        if (sound_output_active() && !registered)
            registered = atexit(sound_close_at_exit) == 0;
        last_ns = sound_now();
        clock_fraction = sound_device.frame = 0;
        ++session;
        running = 1;
        if (sound_output_live())
            set_tick(tick_setting());
    }
}

void sound_mix_stop(void)
{
    running = 0;
    set_tick(0);
    sound_output_close();
}

uint64_t sound_rate(const struct sound_format *format, double pitch)
{
    if (pitch < -32767) pitch = -32767;
    if (pitch > 8191) pitch = 8191;
    double hz = format->wave.nSamplesPerSec * exp2((double)pitch / 4096);
    uint64_t step = (uint64_t)(hz * rate_scale + 0.5);
    return step ? step : 1;
}

static uint64_t block_units(const struct sound_format *format)
{
    return (uint64_t)(format->samples_per_block ? format->samples_per_block : 1) * frame_unit;
}

uint64_t sound_seek(const struct sound_format *format, DWORD offset)
{
    unsigned align = format->wave.nBlockAlign;
    if (!align)
        return 0;
    uint64_t units = block_units(format);
    return (offset / align) * units + ((offset % align) * units + align - 1) / align;
}

DWORD sound_cursor(const struct sound_format *format, uint64_t phase, const struct sound_span *span)
{
    if (phase >= span->frames * frame_unit)
        return span->bytes;
    uint64_t units = block_units(format);
    unsigned align = format->wave.nBlockAlign;
    uint64_t bytes = phase / units * align + (phase % units) * align / units;
    return bytes < span->bytes ? (DWORD)bytes : span->bytes;
}

/* The caller supplies the first frame after the span for interpolation at a
   loop or packet boundary. A one-shot holds its last sample until its end. */
unsigned sound_mix_span(const struct sound_format *format, struct sound_player *player,
                        const struct sound_span *span, const struct sound_span *next,
                        struct sound_pair *samples, unsigned frames)
{
    uint64_t end = span->frames * frame_unit;
    if (player->phase >= end)
        return 0;
    uint64_t remaining = 1 + (end - player->phase - 1) / player->step;
    if (remaining < frames)
        frames = (unsigned)remaining;
    if (samples) {
        /* The phase's frame and fraction, carried from one output frame to
           the next with no 64-bit division (a library call on a 32-bit
           host, several of them per voice and frame before). */
        uint64_t frame = player->phase / frame_unit, whole = player->step / frame_unit;
        unsigned fraction = player->phase % frame_unit, part = player->step % frame_unit;
        /* A source slower than the output gives the same source frame to
           output frames in a row: its pair of samples (and the next frame's,
           once read) is kept for them, and the next frame's is the following
           frame's first. */
        uint64_t held = ~(uint64_t)0;
        int held_next = 0;
        int16_t a[2], b[2];
        for (unsigned i = 0; i < frames; ++i) {
            if (frame != held) {
                if (held_next && frame == held + 1 && frame < span->frames)
                    memcpy(a, b, sizeof(a));
                else
                    sound_sample(format, span, frame, &player->block, a);
                held = frame;
                held_next = 0;
            }
            double left = a[0], right = a[1];
            if (fraction) {
                if (!held_next) {
                    if (frame + 1 < span->frames)
                        sound_sample(format, span, frame + 1, &player->block, b);
                    else if (next && next->frames)
                        sound_sample(format, next, 0, &player->block, b);
                    else
                        memcpy(b, a, sizeof(b));
                    held_next = 1;
                }
                double t = (double)fraction / frame_unit;
                left += (b[0] - a[0]) * t;
                right += (b[1] - a[1]) * t;
            }
            samples[i] = (struct sound_pair){left, right};
            frame += whole;
            fraction += part;
            if (fraction >= frame_unit) {
                fraction -= frame_unit;
                ++frame;
            }
        }
    }
    player->phase += frames * player->step;
    return frames;
}

static int16_t quantize(double value)
{
    if (value >= 32767) return 32767;
    if (value <= -32768) return -32768;
    return (int16_t)lrint(value);
}

static void render(unsigned count)
{
    struct sound_mix sums;
    struct sound_mix *mix = sound_output_active() && count ? &sums : NULL;
    if (mix) {
        memset(mix->dry, 0, count * sizeof(*mix->dry));
        for (unsigned i = 0; i < sound_rooms; ++i)
            memset(mix->send[i], 0, count * sizeof(*mix->send[i]));
    }
    for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next)
        sound_buffer_mix(b, mix, count);
    for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next)
        sound_stream_mix(s, mix, count);
    sound_voice_mix(mix, count);
    if (mix) {
        sound_bus_mix(mix, count);
        int16_t stereo[2 * sound_block_frames];
        for (unsigned i = 0; i < count; ++i) {
            stereo[2 * i] = quantize(mix->dry[i].left);
            stereo[2 * i + 1] = quantize(mix->dry[i].right);
        }
        sound_output_write(stereo, count);
    }
    sound_device.frame += count;
}

void sound_mix_update(int callbacks)
{
    if (!running || rendering)
        return;
    uint64_t now = sound_now();
    uint64_t ns = now >= last_ns ? now - last_ns : 0;
    last_ns = now;
    uint64_t fraction = (ns % 1000000000) * sound_output_rate + clock_fraction;
    uint64_t frames = ns / 1000000000 * sound_output_rate + fraction / 1000000000;
    clock_fraction = fraction % 1000000000;
    unsigned active_session = session;
    rendering = 1;
    if (callbacks || sound_device.flush_due) {
        /* Deliver previously observed completions and zero-time flushes. Reentry
           sees this output frame even if the host is already several frames ahead. */
        sound_device.flush_due = 0;
        render(0);
        if (callbacks)
            sound_stream_notify();
    }
    while (frames && running && active_session == session) {
        unsigned limit = sound_output_active() ? sound_block_frames : sound_output_rate;
        unsigned count = frames < limit ? (unsigned)frames : limit;
        for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next) {
            count = sound_modulate(s, count);
            if (callbacks)
                count = sound_stream_interval(s, count);
        }
        render(count);
        frames -= count;
        if (callbacks)
            sound_stream_notify();
    }
    rendering = 0;
}
