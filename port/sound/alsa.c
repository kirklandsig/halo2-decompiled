/* Optional playback (stereo, or six speakers) through the Linux kernel's
   sound library (ALSA), loaded at run time, for a host without a sound
   server, and the question to its device about its speakers. Linux
   only. */
#ifndef _WIN32
#include "host_output.h"
#include <dlfcn.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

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

/* The library is loaded once a device: the question to the device, asked
   just before the open (output.c), keeps what it loaded, or that it could
   not load it, for the open. HALO2_PORT_SOUND_ALSA_LIBRARY names another
   library with the same calls to load in its place (the sound test's
   stand-in). */
static int kept;

static void *load(void)
{
    const char *path = getenv("HALO2_PORT_SOUND_ALSA_LIBRARY");
    if (kept) {
        kept = 0;
        return library;
    }
    return dlopen(path && *path ? path : "libasound.so.2", RTLD_NOW | RTLD_LOCAL);
}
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

/* Six channels go to the library in the order its device gives for them
   (its channel map), or in the library's usual order for six speakers
   when the device does not say, as its channel maps document it: front
   left, front right, rear left, rear right, centre, low frequency. */
static const unsigned char usual_order[6] = {speaker_front_left, speaker_front_right, speaker_rear_left,
                                             speaker_rear_right, speaker_centre, speaker_low};
static unsigned char kernel_order[6];

/* A channel map as the library gives it: how many channels, then each
   one's position (front left 3, front right 4, rear left 5, rear right 6,
   centre 7, low frequency 8, side left 9, side right 10; the bits above
   the low 16 are flags). The list of maps a device offers gives each with
   a word for its kind before it. */
enum { kernel_front_left = 3, kernel_front_right, kernel_rear_left, kernel_rear_right, kernel_centre, kernel_low,
       kernel_side_left, kernel_side_right, kernel_position_bits = 0xffff };
struct kernel_map { unsigned channels; unsigned position[]; };
struct kernel_offered { int kind; struct kernel_map map; };

/* Where each of the six speakers is in a map of six channels, as output.h
   numbers them (a side pair stands for the rear pair): 1 with order[place]
   set for every place, 0 when the map is not the six speakers. */
static int six_places(const struct kernel_map *map, unsigned char order[6])
{
    unsigned found = 0;
    if (!map || map->channels != 6)
        return 0;
    for (unsigned place = 0; place < 6; ++place) {
        int speaker;
        switch (map->position[place] & kernel_position_bits) {
        case kernel_front_left: speaker = speaker_front_left; break;
        case kernel_front_right: speaker = speaker_front_right; break;
        case kernel_centre: speaker = speaker_centre; break;
        case kernel_low: speaker = speaker_low; break;
        case kernel_rear_left: case kernel_side_left: speaker = speaker_rear_left; break;
        case kernel_rear_right: case kernel_side_right: speaker = speaker_rear_right; break;
        default: return 0;
        }
        if (found & 1u << speaker)
            return 0;
        found |= 1u << speaker;
        order[place] = (unsigned char)speaker;
    }
    return 1;
}

/* The device's own channel map for the six channels it was opened with,
   when the library can say it (the map is the caller's to free). */
static void device_order(void)
{
    struct kernel_map *(*current)(struct kernel_stream *) = dlsym(library, "snd_pcm_get_chmap");
    struct kernel_map *map = current ? current(stream) : NULL;
    if (!six_places(map, kernel_order))
        memcpy(kernel_order, usual_order, sizeof(kernel_order));
    free(map);
}

/* The device opened without waiting, so a busy one fails at once, then
   switched to writes that wait for room; 0 when there is none to play on.
   HALO2_PORT_SOUND_ALSA_DEVICE names a device other than the library's
   default. */
static int open_device(void)
{
    const char *device = getenv("HALO2_PORT_SOUND_ALSA_DEVICE");
    stream = NULL;
    if (open_stream(&stream, device && *device ? device : "default", kernel_playback, kernel_no_wait) < 0 || !stream) {
        stream = NULL;
        return 0;
    }
    if (set_waiting(stream, 0) < 0 ||
        set_shape(stream, kernel_s16le, kernel_interleaved, sound_output_channels(), sound_output_rate, 1,
                  kernel_latency_us) < 0) {
        close_stream(stream);
        stream = NULL;
        return 0;
    }
    if (sound_output_channels() == 6)
        device_order();
    return 1;
}

/* A device that ran dry answers with a broken pipe: that is an underrun.
   The library's own recovery prepares the device again (and resumes it
   after a suspend), then the same frames are written. A device the library
   cannot recover is gone (a card pulled out, a driver that gave up): it is
   let go and one asked for every second (host_output.h). */
static int alsa_play(const int16_t *samples, unsigned frames)
{
    unsigned retries = 0, width = sound_output_channels();
    int16_t ordered[6 * sound_host_period];
    if (!stream) {
        if (!sound_host_device_due() || !open_device())
            return sound_host_lost;
        sound_host_device_back("alsa");
    }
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
        if (written == 0 || ++retries > 4 || recover(stream, (int)written, 1) < 0) {
            close_stream(stream);
            stream = NULL;
            sound_host_device_lost("alsa");
            return sound_host_lost;
        }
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
    if (stream) {
        if (played)
            drain(stream);
        close_stream(stream);
        stream = NULL;
    }
    release();
}

/* ---- The question to the device: does it have six speakers? The device
   (the same one playback opens) is opened without waiting and without the
   library's own channel conversion (flag 0x20000), so it answers with the
   channels it takes itself, and is closed again; nothing is written. A
   device that takes six channels or more and no fewer has them (a
   surround device); one that takes six among others (a card that can
   carry six) has them when it offers a channel map of the six speakers;
   one that takes fewer than six, or offers no such map, has the pair. */
enum { kernel_own_channels = 0x20000 };
struct kernel_shape;

static int offers_six(void *lib, struct kernel_stream *device)
{
    struct kernel_offered **(*offered)(struct kernel_stream *) = dlsym(lib, "snd_pcm_query_chmaps");
    void (*offered_free)(struct kernel_offered **) = dlsym(lib, "snd_pcm_free_chmaps");
    struct kernel_offered **maps = offered && offered_free ? offered(device) : NULL;
    unsigned char order[6];
    int six = 0;
    for (unsigned i = 0; maps && maps[i] && !six; ++i)
        six = six_places(&maps[i]->map, order);
    if (maps)
        offered_free(maps);
    return six;
}

unsigned sound_alsa_speakers(void)
{
    const char *name = getenv("HALO2_PORT_SOUND_ALSA_DEVICE");
    void *lib = library = load();
    kept = 1;
    if (!lib)
        return 0;
    int (*open_device)(struct kernel_stream **, const char *, int, int) = dlsym(lib, "snd_pcm_open");
    int (*close_device)(struct kernel_stream *) = dlsym(lib, "snd_pcm_close");
    int (*messages)(kernel_message) = dlsym(lib, "snd_lib_error_set_handler");
    int (*shape_new)(struct kernel_shape **) = dlsym(lib, "snd_pcm_hw_params_malloc");
    void (*shape_free)(struct kernel_shape *) = dlsym(lib, "snd_pcm_hw_params_free");
    int (*shape_all)(struct kernel_stream *, struct kernel_shape *) = dlsym(lib, "snd_pcm_hw_params_any");
    int (*least)(const struct kernel_shape *, unsigned *) = dlsym(lib, "snd_pcm_hw_params_get_channels_min");
    int (*most)(const struct kernel_shape *, unsigned *) = dlsym(lib, "snd_pcm_hw_params_get_channels_max");
    struct kernel_stream *device = NULL;
    unsigned answer = 0;
    if (messages)
        messages(quiet);
    if (open_device && close_device && shape_new && shape_free && shape_all && least && most &&
        open_device(&device, name && *name ? name : "default", kernel_playback, kernel_no_wait | kernel_own_channels)
            >= 0 && device) {
        struct kernel_shape *shape = NULL;
        unsigned fewest = 0, largest = 0;
        if (shape_new(&shape) >= 0 && shape) {
            if (shape_all(device, shape) >= 0 && least(shape, &fewest) >= 0 && most(shape, &largest) >= 0)
                answer = fewest >= 6 ? 6 : largest < 6 ? 2 : offers_six(lib, device) ? 6 : 2;
            shape_free(shape);
        }
        close_device(device);
    }
    if (messages)
        messages(NULL);
    return answer;
}

const struct sound_sink *sound_alsa_open(void)
{
    static const struct sound_host host = {"alsa", alsa_play, alsa_finish, 0, sound_host_reserve, alsa_holding};
    library = load();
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
    if (open_stream && set_waiting && set_shape && write_frames && recover && drain && close_stream && open_device())
        return sound_host_start(&host);
    release();
    return NULL;
}

#endif
