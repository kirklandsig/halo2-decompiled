/* Mixes all voices into 16-bit samples for the output (output.c).
   Start at sound_mix_update to see how one counter of output frames
   follows the PC's steady clock. Some game calls render the frames due
   before changing a sound. Many calls that set or ask one thing use
   sound_mix_if_step_due. It renders when at least sound_step_frames
   frames are due or a flush waits for the next render.
   While a host output plays, the device's clock thread also renders
   between calls.
   render mixes one block. For a single voice, see sound_rate for pitch,
   sound_seek and sound_cursor for position, and sound_mix_span for
   resampling. */
#define _GNU_SOURCE
#include "state.h"
#include "lanes.h"
#include "music.h"
#include "urgent.h"
#include "voice_source.h"
#include "waits.h"
#include "../runtime/host_faults.h" /* port_host_fault_stack */
#include "../runtime/host_settings.h"
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/* The mixer's state, under the device's lock. A callback of the game's can
   call the device while a render is under way (RENDERING), and can end the
   device and make it again: SESSION counts the starts. */
static int running, rendering;
static unsigned session;
/* The PC's clock at the last update, in nanoseconds, and the part of a frame
   that was left over then, in billionths of a frame. */
static uint64_t last_ns, clock_fraction;

/* The device's clock. The console's sound hardware plays on between the
   game's calls. Here the device renders when it is called, and the game
   calls once a frame, so a long frame would leave the sound card dry.
   While a host output plays, a thread therefore takes the device's lock
   every tick (HALO2_PORT_SOUND_TICK_MS; 0: never) and renders what is due
   (sound_lock_and_mix).

   The game's own thread normally delivers completion callbacks at its
   work call. A synchronous flush or a stream release also delivers pending
   callbacks. During a long graphics wait, this thread can make the work
   call in the game's place (waits.h).

   With a wave file or no output at startup, the game's calls alone set the
   pace. If a host output fails during playback, the clock keeps ticking
   until the mixer stops. Once started, the thread waits between mixer
   runs. It stays until the game ends in an app or the process ends
   elsewhere. Under Wine a process that ends
   just as one of its threads starts or ends can fault. */
enum { default_tick_ms = 10, most_tick_ms = 1000 };
static pthread_mutex_t tick_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t tick_wake = PTHREAD_COND_INITIALIZER;
/* 0: the thread waits. Set under the device's lock and tick_lock together,
   so either is enough to read it. */
static unsigned tick_ms;
static int tick_started;

static void *tick_thread(void *unused)
{
    (void)unused;
    /* The runtime's alternate signal stack for this thread (Linux), so a
       stack overflow on it is reported and not only ends the run. */
    port_host_fault_stack();
    sound_thread_first(sound_mixer_priority);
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
#ifdef PORT_APP
            port_app_wait();
#endif
            sound_lock_and_mix();
            sound_unlock();
            sound_waits_tick((unsigned)pause.tv_sec * 1000 + (unsigned)(pause.tv_nsec / 1000000));
            pthread_mutex_lock(&tick_lock);
        }
    }
    return NULL;
}

static unsigned tick_setting(void)
{
    const char *text = port_setting("HALO2_PORT_SOUND_TICK_MS");
    if (!text)
        return default_tick_ms;
    char *end;
    unsigned long ms = strtoul(text, &end, 10);
    if (*end || *text == '-')
        return default_tick_ms;
    return ms > most_tick_ms ? most_tick_ms : (unsigned)ms;
}

/* The thread's tick from now on, 0 to let it wait. It is started when it is
   first needed. Called under the device's lock, as the mixer starts or
   stops. */
static void set_tick(unsigned ms)
{
    pthread_mutex_lock(&tick_lock);
    if (ms && !tick_started) {
        pthread_t thread;
        tick_started = pthread_create(&thread, NULL, tick_thread, NULL) == 0;
        if (tick_started) {
#ifdef __linux__
            /* so that a run's figures for each thread can tell it apart */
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

/* Pitch counts from the mix's 48,000 frames a second, 4096 to an octave,
   whatever the sound's own rate is: sound_driver_channel_update starts from
   -4597, -501 and -2396 for sounds of 22,050, 44,100 and 32,000 samples a
   second, and sound_driver_channel_playback_rate takes them off again. */
enum { pitch_units_per_octave = 4096 };

double sound_format_pitch(const struct sound_format *format)
{
    return pitch_units_per_octave * log2((double)format->wave.nSamplesPerSec / sound_output_rate);
}

/* Converts a pitch to a voice's step: how far its phase moves for each output
   frame, with frame_unit for one frame of its source. The limits are the game's own
   (sound_driver_channel_properties.cpp): eight octaves down, two up. */
uint64_t sound_rate(double pitch)
{
    if (pitch < -32767) pitch = -32767;
    if (pitch > 8191) pitch = 8191;
    double hz = sound_output_rate * exp2(pitch / pitch_units_per_octave);
    uint64_t step = (uint64_t)(hz * rate_scale + 0.5);
    return step ? step : 1;
}

/* The phase over one block of the format, nBlockAlign bytes. */
static uint64_t block_units(const struct sound_format *format)
{
    return (uint64_t)(format->samples_per_block ? format->samples_per_block : 1) * frame_unit;
}

/* The phase of a place in bytes, rounded up so that sound_cursor gives the
   same place back. If the phase reaches the end of a partial block at the
   end of the span, sound_cursor returns the span's byte count. */
uint64_t sound_seek(const struct sound_format *format, DWORD offset)
{
    unsigned align = format->wave.nBlockAlign;
    if (!align)
        return 0;
    uint64_t units = block_units(format);
    return (offset / align) * units + ((offset % align) * units + align - 1) / align;
}

/* The place in bytes that a phase has reached, the span's end at most. */
DWORD sound_cursor(const struct sound_format *format, uint64_t phase, const struct sound_span *span)
{
    if (phase >= span->frames * frame_unit)
        return span->bytes;
    uint64_t units = block_units(format);
    unsigned align = format->wave.nBlockAlign;
    uint64_t bytes = phase / units * align + (phase % units) * align / units;
    return bytes < span->bytes ? (DWORD)bytes : span->bytes;
}

/* How many source frames are read at a time. Read one extra frame
   to interpolate across the chunk boundary. A fast voice needs more
   for a block and reads again on the way. */
enum { source_chunk = 512 };

/* Read through LAST, at most one chunk and its interpolation sample.
   For a loop FIRST and LAST count on past the end. Read the rest of
   this turn and enough of the next to have one whole turn in hand.
   A very short loop can fill the rest of the chunk by copying it. */
static void source_frames(const struct sound_format *format, struct sound_player *player,
                          const struct sound_span *span, const struct sound_span *next,
                          uint64_t first, uint64_t last, int16_t (*out)[2])
{
    unsigned count = last - first < source_chunk ? (unsigned)(last - first) + 1 : source_chunk + 1;
    if (first >= span->frames)
        first %= span->frames;
    uint64_t inside = span->frames - first;
    unsigned own = inside < count ? (unsigned)inside : count;
    sound_samples(format, span, first, own, &player->block, out);
    if (own == count)
        return;
    if (next == span) {
        unsigned more = count - own;
        if (more > first)
            more = (unsigned)first;
        if (more)
            sound_samples(format, span, 0, more, &player->block, out + own);
        for (unsigned filled = own + more; filled < count; ) {
            unsigned copy = count - filled < filled ? count - filled : filled;
            memcpy(out + filled, out, copy * sizeof(*out));
            filled += copy;
        }
    } else if (next && next->frames) {
        sound_sample(format, next, 0, &player->block, out[own]);
    } else {
        memcpy(out[own], out[own - 1], sizeof(*out));
    }
}

/* Read the two adjacent stereo frames together. Widen before
   subtracting (the difference can be 65535). Subtract as integers
   so equal samples give +0 even when rounding down. */
static inline lanes interpolate(const int16_t source[][2], unsigned fraction)
{
    typedef int16_t samples4 __attribute__((vector_size(8)));
    typedef int integers4 __attribute__((vector_size(16)));
    typedef int integers2 __attribute__((vector_size(8)));
    samples4 pair;
    memcpy(&pair, source, sizeof(pair));
    integers4 both = __builtin_convertvector(pair, integers4);
    integers2 first = {both[0], both[1]}, second = {both[2], both[3]};
    lanes start = __builtin_convertvector(first, lanes);
    lanes change = __builtin_convertvector(second - first, lanes);
    double t = (double)(int)fraction / frame_unit;
    return start + change * t;
}

/* When a mono block fits the chunk, use the two lanes for consecutive
   frames. Both sides of each output frame take the same sample.
   AT and OFFSETS start one step apart and advance two steps at a time.
   The comparison sets a whole lane to -1 when it carries a frame. */
static void interpolate_mono(const int16_t source[][2], unsigned whole, unsigned part, unsigned fraction,
                             struct sound_pair *samples, unsigned frames)
{
    typedef int integers __attribute__((vector_size(8)));
    typedef int16_t shorts __attribute__((vector_size(8)));
    typedef int wide __attribute__((vector_size(16)));
    unsigned next = fraction + part, twice = part * 2;
    integers at = {0, whole + (next >= frame_unit)};
    integers offsets = {fraction, next % frame_unit};
    int step = twice % frame_unit, stride = whole * 2 + (twice >= frame_unit);
    unsigned i = 0;
    for (; i + 1 < frames; i += 2) {
        unsigned k = at[0], j = at[1];
        shorts a, b;
        memcpy(&a, source + k, sizeof(a));
        memcpy(&b, source + j, sizeof(b));
        /* Take one copy of each mono sample and its neighbor. */
        wide both = __builtin_convertvector(__builtin_shufflevector(a, b, 0, 4, 2, 6), wide);
        integers first = {both[0], both[1]}, second = {both[2], both[3]};
        lanes t = __builtin_convertvector(offsets, lanes) / frame_unit;
        lanes pair = __builtin_convertvector(first, lanes) + __builtin_convertvector(second - first, lanes) * t;
        samples[i] = (struct sound_pair){pair[0], pair[0]};
        samples[i + 1] = (struct sound_pair){pair[1], pair[1]};
        offsets += step;
        integers carry = offsets >= frame_unit;
        offsets -= carry & frame_unit;
        at += stride - carry;
    }
    if (i < frames)
        lanes_to(&samples[i], interpolate(source + at[0], offsets[0]));
}

/* Renders at most FRAMES output frames of the span into SAMPLES (NULL: only
   the player moves on) and gives how many there were before the span ended.
   NEXT is what plays after it, the next packet or the same span for a loop:
   the last line goes to its first frame. A loop plays all FRAMES and
   leaves wrapping the final phase to the caller. With no next span the
   last sample is held until its end. */
unsigned sound_mix_span(const struct sound_format *format, struct sound_player *player,
                        const struct sound_span *span, const struct sound_span *next,
                        struct sound_pair *samples, unsigned frames)
{
    uint64_t end = span->frames * frame_unit;
    if (!frames || player->phase >= end)
        return 0;
    /* Only a short packet or a non-looping buffer needs the division. */
    if (next != span && player->phase + (frames - 1) * player->step >= end)
        frames = (unsigned)(1 + (end - player->phase - 1) / player->step);
    if (samples) {
        /* Read a chunk of source frames ahead and refill it when K reaches
           its end. A fast voice may need several chunks for one output block.
           This saves a call per output frame and a test the processor cannot
           predict well, whether the source advances to another frame.
           Keep the source position as K whole frames from BASE plus a
           FRACTION. Computing it anew takes a 64-bit division each time,
           which calls a library on a 32-bit host. */
        uint64_t base = player->phase / frame_unit;
        uint64_t last = (player->phase + (uint64_t)(frames - 1) * player->step) / frame_unit + 1;
        unsigned whole = (unsigned)(player->step / frame_unit);
        unsigned fraction = (unsigned)(player->phase % frame_unit), part = (unsigned)(player->step % frame_unit);
        int16_t source[source_chunk + 1][2];
        unsigned k = 0;
        source_frames(format, player, span, next, base, last, source);
        /* At the output's own rate a voice that is on a frame stays on one,
           and its samples can be copied. When rounding down, the loop produces
           -0 for a zero followed by a negative sample. Skip the copy in
           this mode so the two paths give identical bits. */
        enum { MXCSR_RC_MASK = 0x6000, MXCSR_RC_DOWN = 0x2000 };
        if (player->step == frame_unit && !fraction && frames <= source_chunk &&
            (__builtin_ia32_stmxcsr() & MXCSR_RC_MASK) != MXCSR_RC_DOWN) {
            for (unsigned i = 0; i < frames; ++i)
                samples[i] = (struct sound_pair){source[i][0], source[i][1]};
        } else if (format->wave.nChannels == 1 && last - base <= source_chunk) {
            interpolate_mono(source, whole, part, fraction, samples, frames);
        } else {
            for (unsigned i = 0; i < frames; ++i) {
                if (k >= source_chunk) {
                    base += k;
                    k = 0;
                    source_frames(format, player, span, next, base, last, source);
                }
                lanes_to(&samples[i], interpolate(source + k, fraction));
                fraction += part;
                unsigned carry = fraction >= frame_unit;
                fraction -= carry ? frame_unit : 0;
                k += whole + carry;
            }
        }
    }
    player->phase += frames * player->step;
    return frames;
}

/* Rounds one speaker's sum to a signed 16-bit sample, clipping at either
   limit as the console's arithmetic does. The game starts every bin with
   no headroom, so its loudest fights do reach these limits. */
static int16_t quantize(double value)
{
    if (value >= 32767) return 32767;
    if (value <= -32768) return -32768;
    return (int16_t)lrint(value);
}

/* The four further speakers' sums and all six speakers' samples of the one
   block that is being rendered (struct sound_mix; under the device's lock). */
static struct sound_pair center_low[sound_block_frames], rear[sound_block_frames];
static int16_t speakers[sound_output_most_channels * sound_block_frames];

/* The next COUNT frames of everything that plays. Without an output, or
   with a COUNT of 0, nothing is summed: the voices only move on, and packets
   that are over are given back. */
static void render(unsigned count)
{
    struct sound_mix sums;
    struct sound_mix *mix = sound_output_active() && count ? &sums : NULL;
    if (mix) {
        mix->frames = count;
        memset(mix->dry, 0, count * sizeof(*mix->dry));
        for (unsigned i = 0; i < sound_rooms; ++i)
            memset(mix->send[i], 0, count * sizeof(*mix->send[i]));
        mix->center_low = mix->rear = NULL;
        if (sound_output_channels() == 6) {
            mix->center_low = center_low;
            mix->rear = rear;
            memset(center_low, 0, count * sizeof(*center_low));
            memset(rear, 0, count * sizeof(*rear));
        }
    }
    for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next) {
        sound_buffer_mix(b, mix, count);
    }
    for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next)
        sound_stream_mix(s, mix, count);
    sound_voice_mix(mix, count);
    if (mix) {
        sound_bus_mix(mix, count);
        if (mix->center_low) {
            for (unsigned i = 0; i < count; ++i) {
                int16_t *frame = speakers + sound_output_most_channels * i;
                frame[speaker_front_left] = quantize(mix->dry[i].left);
                frame[speaker_front_right] = quantize(mix->dry[i].right);
                frame[speaker_center] = quantize(mix->center_low[i].left);
                frame[speaker_low] = quantize(mix->center_low[i].right);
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

/* A program that was stopped, or a PC that slept (Windows' clock counts the
   sleep), comes back to a clock that is far ahead. Rendering a night would
   hold the game up for minutes, for sound that nobody hears.
   - While the clock thread runs, the device looks at the time every tick. More
     than asleep_s between two looks is such a stop: none of it is rendered,
     and a line being spoken goes on at the word it had reached.
   - Without the thread one call renders most_elapsed_s at most, and every
     sound goes on from there. */
enum { most_elapsed_s = 60, asleep_s = 2 };

/* The frames due at the clock's time NOW. LEFT_OVER gets the part of the next
   one that has gone by, in thousand millionths. */
static uint64_t frames_due(uint64_t now, uint64_t *left_over)
{
    const uint64_t ns_per_second = 1000000000;
    uint64_t ns = now >= last_ns ? now - last_ns : 0;
    if (tick_ms && ns > asleep_s * ns_per_second)
        ns = 0;
    if (ns > most_elapsed_s * ns_per_second)
        ns = most_elapsed_s * ns_per_second;
    /* The elapsed time cap keeps the product within 64 bits. */
    uint64_t scaled = ns * sound_output_rate + clock_fraction;
    *left_over = scaled % ns_per_second;
    return scaled / ns_per_second;
}

/* The frames that sound_mix_update would render now. */
uint64_t sound_frames_due(void)
{
    uint64_t left_over;
    return running && !rendering ? frames_due(sound_now(), &left_over) : 0;
}

/* Renders the frames due by now if they are a step of the oscillators or
   more, or if a flush waits for the next render. */
void sound_mix_if_step_due(void)
{
    if (sound_device.flush_due || sound_frames_due() >= sound_step_frames)
        sound_mix_update(0);
}

/* Renders the frames due by now. With CALLBACKS set, this is the game's
   work call. First deliver any pending packet callbacks. Then stop at
   each new packet completion that needs a callback so the game can
   supply the next packet at that frame. */
void sound_mix_update(int callbacks)
{
    if (!running || rendering)
        return;
    uint64_t now = sound_now();
    uint64_t frames = frames_due(now, &clock_fraction);
    last_ns = now;
    unsigned active_session = session;
    rendering = 1;
    if (callbacks || sound_device.flush_due) {
        /* First what ended before this call, and flushes for this moment. A
           call that a callback makes finds the device at this frame, even if
           the clock is some frames ahead. */
        sound_device.flush_due = 0;
        render(0);
        if (callbacks)
            sound_stream_notify();
    }
    while (frames && running && active_session == session) {
        unsigned limit = sound_output_active() ? sound_block_frames : sound_output_rate;
        unsigned count = frames < limit ? (unsigned)frames : limit;
        for (LPDIRECTSOUNDSTREAM s = sound_device.streams; callbacks && s; s = s->next)
            count = sound_stream_interval(s, count);
        render(count);
        frames -= count;
        if (callbacks)
            sound_stream_notify();
    }
    rendering = 0;
}
