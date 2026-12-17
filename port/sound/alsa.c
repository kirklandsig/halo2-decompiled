/* Optional playback (stereo, or six speakers) through the Linux kernel's
   sound library (ALSA), loaded at run time, for a host without a sound
   server. Linux only. */
#ifndef _WIN32
#include "host_output.h"
#include <dlfcn.h>
#include <errno.h>
#include <stdlib.h>

/* The library's public interface, as its documentation gives it: a
   playback stream is 0, opening without waiting is mode 1, signed 16-bit
   little-endian samples are format 2, interleaved writes are access 3.
   Sizes in frames are the platform's long. */
enum { kernel_playback = 0, kernel_no_wait = 1, kernel_s16le = 2, kernel_interleaved = 3 };
struct kernel_stream;
typedef void (*kernel_message)(const char *file, int line, const char *function, int error, const char *format, ...);

/* The device is asked for 50 ms of buffer (sound_host_reserve), so a write
   waits at most that. */
enum { kernel_latency_us = sound_host_reserve / (sound_output_rate / 1000) * 1000 };

static void *library;
static struct kernel_stream *stream;
static int (*open_stream)(struct kernel_stream **, const char *, int, int);
static int (*set_waiting)(struct kernel_stream *, int);
static int (*set_shape)(struct kernel_stream *, int, int, unsigned, unsigned, int, unsigned);
static long (*write_frames)(struct kernel_stream *, const void *, unsigned long);
static int (*recover)(struct kernel_stream *, int, int);
static int (*drain)(struct kernel_stream *);
static int (*close_stream)(struct kernel_stream *);
static int (*set_messages)(kernel_message);
static int (*delay)(struct kernel_stream *, long *);

/* The library prints its own reasons for a failure; the output gives one
   line of its own instead. */
static void quiet(const char *file, int line, const char *function, int error, const char *format, ...)
{
    (void)file;
    (void)line;
    (void)function;
    (void)error;
    (void)format;
}

/* Six channels go to the library in its own order for six speakers, as
   its channel maps document it: front left, front right, rear left, rear
   right, centre, low frequency. */
static const unsigned char kernel_order[6] = {speaker_front_left, speaker_front_right, speaker_rear_left,
                                              speaker_rear_right, speaker_centre, speaker_low};

/* A device that ran dry answers with a broken pipe: that is an underrun.
   The library's own recovery prepares the device again (and resumes it
   after a suspend), then the same frames are written. */
static int alsa_play(const int16_t *samples, unsigned frames)
{
    unsigned retries = 0, width = sound_output_channels();
    int16_t ordered[6 * sound_host_period];
    if (width == 6) {
        for (unsigned i = 0; i < frames && i < sound_host_period; ++i)
            for (unsigned c = 0; c < 6; ++c)
                ordered[6 * i + c] = samples[6 * i + kernel_order[c]];
        samples = ordered;
    }
    while (frames) {
        long written = write_frames(stream, samples, frames);
        if (written > 0) {
            samples += width * written;
            frames -= (unsigned)written;
            retries = 0;
            continue;
        }
        if (written == -EPIPE)
            sound_host_underrun();
        if (written == 0 || ++retries > 4 || recover(stream, (int)written, 1) < 0)
            return 0;
    }
    return 1;
}

/* The frames written and not played yet, by the library's delay (the
   queue follows the device's clock with it); unknown without the call, or
   when the device is not running. */
static unsigned alsa_holding(void)
{
    long frames;
    return delay && delay(stream, &frames) >= 0 && frames >= 0 ? (unsigned)frames : sound_host_unknown;
}

static void release(void)
{
    if (set_messages)
        set_messages(NULL);
    dlclose(library);
    library = NULL;
}

static void alsa_finish(int played)
{
    if (played)
        drain(stream);
    close_stream(stream);
    stream = NULL;
    release();
}

/* HALO2_PORT_SOUND_ALSA_DEVICE names a device other than the library's
   default; HALO2_PORT_SOUND_ALSA_LIBRARY names another library with the
   same calls to load in its place (the sound test's stand-in). */
const struct sound_sink *sound_alsa_open(void)
{
    static const struct sound_host host = {"alsa", alsa_play, alsa_finish, 0, sound_host_reserve, alsa_holding};
    const char *path = getenv("HALO2_PORT_SOUND_ALSA_LIBRARY");
    const char *device = getenv("HALO2_PORT_SOUND_ALSA_DEVICE");
    library = dlopen(path && *path ? path : "libasound.so.2", RTLD_NOW | RTLD_LOCAL);
    if (!library)
        return NULL;
    open_stream = dlsym(library, "snd_pcm_open");
    set_waiting = dlsym(library, "snd_pcm_nonblock");
    set_shape = dlsym(library, "snd_pcm_set_params");
    write_frames = dlsym(library, "snd_pcm_writei");
    recover = dlsym(library, "snd_pcm_recover");
    drain = dlsym(library, "snd_pcm_drain");
    close_stream = dlsym(library, "snd_pcm_close");
    set_messages = dlsym(library, "snd_lib_error_set_handler");
    delay = dlsym(library, "snd_pcm_delay");
    if (set_messages)
        set_messages(quiet);
    stream = NULL;
    /* Opened without waiting, so a busy device fails at once, then
       switched to writes that wait for room. */
    if (open_stream && set_waiting && set_shape && write_frames && recover && drain && close_stream &&
        open_stream(&stream, device && *device ? device : "default", kernel_playback, kernel_no_wait) >= 0 &&
        stream) {
        if (set_waiting(stream, 0) >= 0 &&
            set_shape(stream, kernel_s16le, kernel_interleaved, sound_output_channels(), sound_output_rate, 1,
                      kernel_latency_us) >= 0)
            return sound_host_start(&host);
        close_stream(stream);
        stream = NULL;
    }
    release();
    return NULL;
}

#endif
