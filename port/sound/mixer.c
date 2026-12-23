/* Render elapsed host time once for all voices, including packet and loop
   boundaries, on the game's calls and, while a host output plays, on the
   device's own clock between them. */
#define _GNU_SOURCE
#include "state.h"
#include "music.h"
#include "voice_source.h"
#include "../runtime/host_faults.h" /* port_host_fault_stack */
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static int running, rendering;
static unsigned session;
static uint64_t last_ns, clock_fraction;
static double guard = 1; /* the whole mix's gain (keep_under_full_scale) */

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
    /* The runtime's alternate signal stack for this thread (Linux), so a
       stack overflow on it is reported and not only ends the run. */
    port_host_fault_stack();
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
        /* The music's decoder is read from the disk here, before the clock
           starts, and not in the middle of the title's first sounds. */
        if (sound_output_active())
            sound_music_prepare();
        last_ns = sound_now();
        clock_fraction = sound_device.frame = 0;
        guard = 1;
        sound_deep_start();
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

/* Pitch counts from the mix's 48,000 frames a second, 4096 to an octave, whatever the sound's own
   rate is: function_21fa80 starts from -4597, -501 and -2396 for sounds of 22,050, 44,100 and
   32,000 samples a second, and function_21f650 takes the same numbers off again. */
double sound_format_pitch(const struct sound_format *format)
{
    return 4096 * log2((double)format->wave.nSamplesPerSec / sound_output_rate);
}

uint64_t sound_rate(double pitch)
{
    if (pitch < -32767) pitch = -32767;
    if (pitch > 8191) pitch = 8191;
    double hz = sound_output_rate * exp2(pitch / 4096);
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

/* The source frames the span's loop reads at a time, with one more after
   them for interpolation. A voice faster than the output by more than
   this allows reads again part way. */
enum { source_chunk = 512 };

/* The source frames from FIRST (always inside the span) up to LAST, or
   source_chunk + 1 of them if fewer. LAST may be the frame after the
   span's last: that one is the next span's first, or with no next span
   the last frame again. */
static void source_frames(const struct sound_format *format, struct sound_player *player,
                          const struct sound_span *span, const struct sound_span *next,
                          uint64_t first, uint64_t last, int16_t (*out)[2])
{
    unsigned count = last - first < source_chunk ? (unsigned)(last - first) + 1 : source_chunk + 1;
    uint64_t inside = span->frames - first;
    unsigned own = inside < count ? (unsigned)inside : count;
    sound_samples(format, span, first, own, &player->block, out);
    for (unsigned j = own; j < count; ++j) {
        if (next && next->frames)
            sound_sample(format, next, 0, &player->block, out[j]);
        else
            memcpy(out[j], out[j - 1], sizeof(out[j]));
    }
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
        /* Every source frame the output frames read (each one's own and
           the one after it) is read first, all together, so the loop
           below takes its two frames with no test or call. It read them
           one at a time, through a test of whether the source frame had
           moved on that the processor could not guess, and a call for
           each; this form takes 30 to 45% less time in sample fetching
           (2026-12-16). The phase's frame (as K frames from BASE) and its
           fraction are carried from one output frame to the next with no
           64-bit division (a library call on a 32-bit host). A frame with
           no fraction adds its difference times zero, which leaves its
           sample as it is, so every value is the same to the bit as
           before. */
        uint64_t base = player->phase / frame_unit;
        uint64_t last = (player->phase + (uint64_t)(frames - 1) * player->step) / frame_unit + 1;
        unsigned whole = (unsigned)(player->step / frame_unit);
        unsigned fraction = (unsigned)(player->phase % frame_unit), part = (unsigned)(player->step % frame_unit);
        int16_t source[source_chunk + 1][2];
        unsigned k = 0;
        source_frames(format, player, span, next, base, last, source);
        for (unsigned i = 0; i < frames; ++i) {
            if (k >= source_chunk) {
                base += k;
                k = 0;
                source_frames(format, player, span, next, base, last, source);
            }
            const int16_t *a = source[k], *b = source[k + 1];
            double left = a[0], right = a[1];
            double t = (double)(int)fraction / frame_unit;
            left += (b[0] - a[0]) * t;
            right += (b[1] - a[1]) * t;
            samples[i] = (struct sound_pair){left, right};
            fraction += part;
            unsigned carry = fraction >= frame_unit;
            fraction -= carry ? frame_unit : 0;
            k += whole + carry;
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

/* The six speakers' own sums and samples (struct sound_mix). The mixer
   renders one block at a time under the device's lock. */
static struct sound_pair centre_low[sound_block_frames], rear[sound_block_frames];
static int16_t speakers[sound_output_most * sound_block_frames];

/* The guard against full scale. Where many loud voices add up to more than
   the output's 16 bits hold, cutting each speaker's peaks flat adds a rasp
   and moves the sound towards the speakers that are not cut. The whole mix
   is therefore turned down, every speaker by the same gain, by as much as
   its loudest sample asks for. The gain comes down to what the block's
   loudest sample asks for in one straight line over the block's first
   guard_fall frames, or over the frames up to that sample where it comes
   sooner (the device adds no delay to look further), and stays there until
   that sample: a gain that only followed each sample would cut the side of
   a deep wave flat as it rises. Then it goes back up in a line that would
   take guard_rise frames from nothing to one (0.4 s after a peak 4 dB
   over). While the mix stays under full scale and the gain is at one no
   sample is touched. */
enum { guard_fall = 64, guard_rise = sound_output_rate };

static double most_gain(double value)
{
    return value > 32767 ? 32767 / value : value < -32768 ? -32768 / value : 1;
}

static double lesser(double a, double b) { return a < b ? a : b; }

static void keep_under_full_scale(struct sound_mix *mix, unsigned count)
{
    struct sound_pair *sums[] = {mix->dry, mix->centre, mix->rear};
    unsigned pairs = mix->centre ? 3 : 1, loudest = 0;
    double most[sound_block_frames], least = 1, from = guard;
    for (unsigned i = 0; i < count; ++i) {
        most[i] = 1;
        for (unsigned p = 0; p < pairs; ++p)
            most[i] = lesser(most[i], lesser(most_gain(sums[p][i].left), most_gain(sums[p][i].right)));
        if (most[i] < least) {
            least = most[i];
            loudest = i;
        }
    }
    if (least >= 1 && guard >= 1)
        return;
    unsigned fall = loudest < guard_fall ? loudest + 1 : guard_fall;
    for (unsigned i = 0; i < count; ++i) {
        double next = guard + 1.0 / guard_rise;
        if (least < from && i <= loudest)
            next = i < fall ? from + (least - from) * (i + 1) / fall : least;
        guard = lesser(1, lesser(next, most[i]));
        for (unsigned p = 0; p < pairs; ++p) {
            sums[p][i].left *= guard;
            sums[p][i].right *= guard;
        }
    }
}

static void render(unsigned count)
{
    struct sound_mix sums;
    struct sound_mix *mix = sound_output_active() && count ? &sums : NULL;
    if (mix) {
        memset(mix->dry, 0, count * sizeof(*mix->dry));
        for (unsigned i = 0; i < sound_rooms; ++i)
            memset(mix->send[i], 0, count * sizeof(*mix->send[i]));
        mix->centre = mix->rear = NULL;
        if (sound_output_channels() == 6) {
            mix->centre = centre_low;
            mix->rear = rear;
            memset(centre_low, 0, count * sizeof(*centre_low));
            memset(rear, 0, count * sizeof(*rear));
        }
    }
    for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next)
        sound_buffer_mix(b, mix, count);
    for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next)
        sound_stream_mix(s, mix, count);
    sound_voice_mix(mix, count);
    if (mix) {
        sound_bus_mix(mix, count);
        sound_deep_take(mix, count);
        keep_under_full_scale(mix, count);
        if (mix->centre) {
            for (unsigned i = 0; i < count; ++i) {
                int16_t *frame = speakers + sound_output_most * i;
                frame[speaker_front_left] = quantize(mix->dry[i].left);
                frame[speaker_front_right] = quantize(mix->dry[i].right);
                frame[speaker_centre] = quantize(mix->centre[i].left);
                frame[speaker_low] = quantize(mix->centre[i].right);
                frame[speaker_rear_left] = quantize(mix->rear[i].left);
                frame[speaker_rear_right] = quantize(mix->rear[i].right);
            }
            sound_output_write(speakers, count);
        } else {
            int16_t stereo[2 * sound_block_frames];
            for (unsigned i = 0; i < count; ++i) {
                stereo[2 * i] = quantize(mix->dry[i].left);
                stereo[2 * i + 1] = quantize(mix->dry[i].right);
            }
            sound_output_write(stereo, count);
        }
    }
    sound_device.frame += count;
}

/* The most time one call renders, in seconds. Only a program that was
   stopped, or a machine that slept (Windows' clock counts the sleep), comes
   back to more. Rendering a minute with 24 voices takes over a second, all
   of it under the device's lock, so a night's sleep would hold the game up
   for many minutes for sound nobody hears; the time beyond this is left
   out, and every sound goes on from where it is.
   While the clock thread runs, the device looks at the time every 10 ms,
   so more than asleep_s between two looks is such a stop: none of it is
   rendered. (A minute of it was: every sound jumped that far ahead, so a
   line being spoken was lost and the music was elsewhere, and the game was
   held up for over half a second with 24 voices.) */
enum { most_elapsed_s = 60, asleep_s = 2 };

void sound_mix_update(int callbacks)
{
    if (!running || rendering)
        return;
    uint64_t now = sound_now();
    uint64_t ns = now >= last_ns ? now - last_ns : 0;
    if (tick_ms && ns > asleep_s * 1000000000ull)
        ns = 0;
    if (ns > most_elapsed_s * 1000000000ull)
        ns = most_elapsed_s * 1000000000ull;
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
