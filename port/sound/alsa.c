/* Plays stereo or six channels through ALSA on Linux and asks the
   device how many speakers it has. This optional output loads the
   library at run time for a host without a sound server.
   Start at sound_alsa_speakers for the speaker query and sound_alsa_open
   for playback. */
#ifndef _WIN32
#include "host_output.h"
#include "output_linux.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* The library's public interface, as its documentation gives it: a
   playback stream is 0, opening without waiting is mode 1, signed 16-bit
   little-endian samples are format 2, interleaved writes are access 3.
   Sizes in frames are the platform's long. */
enum { alsa_playback = 0, alsa_no_wait = 1, alsa_s16le = 2, alsa_interleaved = 3 };
struct alsa_stream;
typedef void (*alsa_message)(const char *file, int line, const char *function, int error, const char *format, ...);

enum { alsa_allow_resampling = 1, alsa_silent_recovery = 1, alsa_retry_limit = 4 };
/* The device is asked for 100 ms of buffer (sound_host_reserve). */
enum { alsa_latency_us = sound_host_reserve / (sound_output_rate / 1000) * 1000 };

static void *library;
static struct alsa_stream *stream;
/* The channels the device was opened with: the output's, or two when it
   has no six (sound_fold_down). The library's usual device takes any
   number, but of six on a device of two it plays the front pair alone. So
   the device itself is asked first (try_six_channels). */
static unsigned device_channels;

/* The speaker question loaded the library and left it to the open (output_linux.h). */
static int kept;
/* The last answer of sound_alsa_speakers: 6 or 2, or 0 when the device gave none or was not asked yet. */
static unsigned told_speakers;

static int (*open_stream)(struct alsa_stream **, const char *, int, int);
static int (*set_nonblocking)(struct alsa_stream *, int);
static int (*set_shape)(struct alsa_stream *, int, int, unsigned, unsigned, int, unsigned);
static long (*write_frames)(struct alsa_stream *, const void *, unsigned long);
static int (*recover)(struct alsa_stream *, int, int);
static int (*drain)(struct alsa_stream *);
static int (*close_stream)(struct alsa_stream *);
static int (*set_messages)(alsa_message);
static int (*delay)(struct alsa_stream *, long *);

/* Suppresses ALSA's error messages so the output can report a failure
   in one line of its own. */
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
   left, front right, rear left, rear right, center, low frequency. */
static const unsigned char usual_order[6] = {speaker_front_left, speaker_front_right, speaker_rear_left,
                                             speaker_rear_right, speaker_center, speaker_low};
static unsigned char alsa_order[6];

/* A channel map as the library gives it: how many channels, then each
   one's position (front left 3, front right 4, rear left 5, rear right 6,
   center 7, low frequency 8, side left 9, side right 10; the bits above
   the low 16 are flags). The list of maps a device offers gives each with
   a word for its kind before it. */
enum { alsa_front_left = 3, alsa_front_right, alsa_rear_left, alsa_rear_right, alsa_center, alsa_low,
       alsa_side_left, alsa_side_right, alsa_position_bits = 0xffff };
struct alsa_map { unsigned channels; unsigned position[]; };
struct alsa_offered { int kind; struct alsa_map map; };

/* Where each of the six speakers is in a map of six channels, as output.h
   numbers them (a side pair stands for the rear pair): 1 with order[place]
   set for every place, 0 when the map is not the six speakers. */
static int six_places(const struct alsa_map *map, unsigned char order[6])
{
    unsigned found = 0;
    if (!map || map->channels != 6)
        return 0;
    for (unsigned place = 0; place < 6; ++place) {
        int speaker;
        switch (map->position[place] & alsa_position_bits) {
        case alsa_front_left: speaker = speaker_front_left; break;
        case alsa_front_right: speaker = speaker_front_right; break;
        case alsa_center: speaker = speaker_center; break;
        case alsa_low: speaker = speaker_low; break;
        case alsa_rear_left: case alsa_side_left: speaker = speaker_rear_left; break;
        case alsa_rear_right: case alsa_side_right: speaker = speaker_rear_right; break;
        default: return 0;
        }
        if (found & 1u << speaker)
            return 0;
        found |= 1u << speaker;
        order[place] = (unsigned char)speaker;
    }
    return 1;
}

/* Writes the frames in the device's channel order. Returns 1 if the
   device takes every frame, or 0 if playback fails.
   A device that runs dry reports a broken pipe (an underrun).
   The library prepares the device again or resumes it after a suspend.
   Playback then retries the unwritten frames. */
static int alsa_play(const int16_t *samples, unsigned frames)
{
    unsigned retries = 0, width = device_channels;
    int16_t ordered[6 * sound_host_period];
    if (!stream)
        return 0; /* no device yet: the queue looks for one */
    if (width != sound_output_channels()) {
        sound_fold_down(ordered, samples, frames);
        samples = ordered;
    } else if (width == 6) {
        for (unsigned i = 0; i < frames && i < sound_host_period; ++i)
            for (unsigned c = 0; c < 6; ++c)
                ordered[6 * i + c] = samples[6 * i + alsa_order[c]];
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
        if (written == 0 || ++retries > alsa_retry_limit ||
            recover(stream, (int)written, alsa_silent_recovery) < 0)
            return 0;
    }
    return 1;
}

/* The frames written and not played yet, by the library's delay (the
   queue follows the device's clock with it). Unknown without the call,
   when it fails or when the delay is negative. */
static unsigned alsa_holding(void)
{
    long frames;
    return delay && delay(stream, &frames) >= 0 && frames >= 0 ? (unsigned)frames : sound_host_unknown;
}

/* Unloads the sound library. It gives back the configuration first that the library read
   at an open: unloading alone leaves that behind (about 70 KB each time), and a wait for
   a card opens the library every second. */
static void release(void)
{
    int (*forget_settings)(void) = dlsym(library, "snd_config_update_free_global");
    if (forget_settings)
        forget_settings();
    if (set_messages)
        set_messages(NULL);
    dlclose(library);
    library = NULL;
}

static void alsa_finish(int played)
{
    if (!stream)
        return;
    if (played)
        drain(stream);
    close_stream(stream);
    stream = NULL;
    release();
}

/* The device's own channel order for the six channels it was opened with,
   or the usual order when the library gives no usable map. */
static void device_order(void)
{
    struct alsa_map *(*current)(struct alsa_stream *) = dlsym(library, "snd_pcm_get_chmap");
    struct alsa_map *map = current ? current(stream) : NULL;
    if (!six_places(map, alsa_order))
        memcpy(alsa_order, usual_order, sizeof(alsa_order));
    free(map);
}

/* ---- What the playback device itself takes. ---- */
enum { alsa_own_channels = 0x20000 };
struct alsa_shape;
/* The fewest and the most channels of the device, and whether it offers a map of the six speakers. The map is looked for
   only where the two numbers leave the speakers open, and six_map is 0 otherwise (ask_device). */
struct alsa_own { unsigned fewest, most; int six_map; };

static int offers_six(void *lib, struct alsa_stream *device)
{
    struct alsa_offered **(*offered)(struct alsa_stream *) = dlsym(lib, "snd_pcm_query_chmaps");
    void (*offered_free)(struct alsa_offered **) = dlsym(lib, "snd_pcm_free_chmaps");
    struct alsa_offered **maps = offered && offered_free ? offered(device) : NULL;
    unsigned char order[6];
    int six = 0;
    for (unsigned i = 0; maps && maps[i] && !six; ++i)
        six = six_places(&maps[i]->map, order);
    if (maps)
        offered_free(maps);
    return six;
}

/* Loads the calls shared by the speaker query and playback. Returns the
   selected device name, or NULL if the library could not be loaded. */
static const char *load_alsa(void)
{
    const char *name = port_setting("HALO2_PORT_SOUND_ALSA_DEVICE");
    library = sound_load_library("HALO2_PORT_SOUND_ALSA_LIBRARY", "libasound.so.2", library, &kept);
    if (!library)
        return NULL;
    open_stream = dlsym(library, "snd_pcm_open");
    close_stream = dlsym(library, "snd_pcm_close");
    set_messages = dlsym(library, "snd_lib_error_set_handler");
    return name ? name : "default";
}

/* Asks the device NAME for its own channels. Returns 1 with the answer in OWN, or 0 if the query fails.
   Opens the device without waiting and with ALSA's channel conversion off (flag 0x20000), and closes it
   again without writing anything. Looks for a map only where the numbers leave the speakers open. */
static int ask_device(const char *name, struct alsa_own *own)
{
    int (*shape_new)(struct alsa_shape **) = dlsym(library, "snd_pcm_hw_params_malloc");
    void (*shape_free)(struct alsa_shape *) = dlsym(library, "snd_pcm_hw_params_free");
    int (*shape_all)(struct alsa_stream *, struct alsa_shape *) = dlsym(library, "snd_pcm_hw_params_any");
    int (*least)(const struct alsa_shape *, unsigned *) = dlsym(library, "snd_pcm_hw_params_get_channels_min");
    int (*most)(const struct alsa_shape *, unsigned *) = dlsym(library, "snd_pcm_hw_params_get_channels_max");
    struct alsa_stream *device = NULL;
    int answered = 0;
    if (set_messages)
        set_messages(quiet);
    if (open_stream && close_stream && shape_new && shape_free && shape_all && least && most &&
        open_stream(&device, name, alsa_playback, alsa_no_wait | alsa_own_channels) >= 0 && device) {
        struct alsa_shape *shape = NULL;
        *own = (struct alsa_own){0, 0, 0};
        if (shape_new(&shape) >= 0 && shape) {
            answered = shape_all(device, shape) >= 0 && least(shape, &own->fewest) >= 0 && most(shape, &own->most) >= 0;
            if (answered && own->fewest > 1 && own->fewest != 6 && own->most >= 6)
                own->six_map = offers_six(library, device);
            shape_free(shape);
        }
        close_stream(device);
    }
    if (set_messages)
        set_messages(NULL);
    return answered;
}

/* Asks the playback device which speaker layout to use. Returns 6
   for surround, 2 for stereo or 0 if the query fails.
   Choose surround if the minimum is six channels. Otherwise require a
   minimum above one, a maximum of at least six and a map of the six
   speakers. Choose stereo in all other cases where the query succeeds.
   The minimum excludes devices that also accept mono. A connection to
   PipeWire can accept any channel count and offer a map for each without
   telling us how many speakers there are. */
unsigned sound_alsa_speakers(void)
{
    struct alsa_own own;
    const char *name = load_alsa();
    kept = 1; /* Playback reuses even a failed load. */
    told_speakers = 0;
    if (name && ask_device(name, &own))
        told_speakers = own.fewest == 6 || own.six_map ? 6 : 2;
    return told_speakers;
}

/* Returns 1 if playback should try six channels on the named device.
   Try six if the speaker query chose six, if the device gives no answer,
   or if its maximum is at least six. */
static int try_six_channels(const char *name)
{
    struct alsa_own own;
    return told_speakers == 6 || !ask_device(name, &own) || own.most >= 6;
}

static int take_shape(unsigned channels)
{
    return set_shape(stream, alsa_s16le, alsa_interleaved, channels, sound_output_rate,
                     alsa_allow_resampling, alsa_latency_us) >= 0;
}

const struct sound_host sound_alsa_host = {"alsa", alsa_play, alsa_finish, 0, sound_host_reserve, alsa_holding};

/* Opens the playback device. Returns 1 on success, 0 if a later attempt
   may succeed, or -1 if the library or a required part is missing.
   HALO2_PORT_SOUND_ALSA_DEVICE selects a device in place of the default.
   If the device has no six channels or refuses them, the output tries stereo. */
int sound_alsa_open(void)
{
    const char *device = load_alsa();
    if (!device)
        return -1;
    set_nonblocking = dlsym(library, "snd_pcm_nonblock");
    set_shape = dlsym(library, "snd_pcm_set_params");
    write_frames = dlsym(library, "snd_pcm_writei");
    recover = dlsym(library, "snd_pcm_recover");
    drain = dlsym(library, "snd_pcm_drain");
    delay = dlsym(library, "snd_pcm_delay");
    int six = sound_output_channels() == 6 && try_six_channels(device);
    told_speakers = 0; /* A retry can find a different card. */
    if (set_messages)
        set_messages(quiet);
    stream = NULL;
    /* Opened without waiting, so a busy device fails at once, then
       switched to writes that wait for room. */
    int usable = open_stream && set_nonblocking && set_shape && write_frames && recover && drain && close_stream;
    int error = usable ? open_stream(&stream, device, alsa_playback, alsa_no_wait) : 0;
    if (error >= 0 && stream) {
        int opened = set_nonblocking(stream, 0) >= 0;
        /* The count is read again: during an open that takes long, sound_output_channels() can go from six to two. */
        device_channels = six ? sound_output_channels() : 2;
        if (opened && !take_shape(device_channels)) {
            opened = device_channels == 6 && take_shape(2);
            device_channels = 2;
        }
        if (opened) {
            if (device_channels == 6)
                device_order();
            else if (sound_output_channels() == 6)
                sound_tell_folded("alsa");
            return 1;
        }
        close_stream(stream);
        stream = NULL;
    }
    release();
    /* ENXIO: the library lacks a part of its own that the device needs, such
       as the 32-bit way to the desktop's sound server. No wait brings that. */
    return usable && error != -ENXIO ? 0 : -1;
}

#endif
