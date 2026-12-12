/* Render elapsed host time once for all voices, including packet and loop boundaries. */
#include "state.h"
#include <math.h>
#include <stdlib.h>

static int running, rendering;
static unsigned session;
static uint64_t last_ns, clock_fraction;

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
    }
}

void sound_mix_stop(void)
{
    running = 0;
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
        uint64_t phase = player->phase;
        for (unsigned i = 0; i < frames; ++i, phase += player->step) {
            uint64_t frame = phase / frame_unit;
            unsigned fraction = phase % frame_unit;
            int16_t a[2], b[2];
            sound_sample(format, span, frame, &player->block, a);
            double left = a[0], right = a[1];
            if (fraction) {
                if (frame + 1 < span->frames)
                    sound_sample(format, span, frame + 1, &player->block, b);
                else if (next && next->frames)
                    sound_sample(format, next, 0, &player->block, b);
                else
                    memcpy(b, a, sizeof(b));
                double t = (double)fraction / frame_unit;
                left += (b[0] - a[0]) * t;
                right += (b[1] - a[1]) * t;
            }
            samples[i] = (struct sound_pair){left, right};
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
