/* Optional playback (stereo, or six speakers) through the dynamically
   loaded PulseAudio simple library. */
#include "host_output.h"
#include <dlfcn.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

/* Playback direction and signed little-endian samples in the public PulseAudio ABI. */
enum pulse_direction { pulse_playback = 1 };
enum pulse_format { pulse_s16le = 3 };
struct pulse_spec { enum pulse_format format; uint32_t rate; uint8_t channels; };
/* The public buffer description, in bytes: the largest buffer, the target
   fill, the fill before playback starts, the least request and the
   recording fragment. All ones leaves a field to the server. */
struct pulse_buffer { uint32_t largest, target, start, request, fragment; };
/* The public channel map: how many channels, then each one's position
   (front left 1, front right 2, centre 3, rear left 5, rear right 6, low
   frequency 7), for at most 32. Six speakers name theirs in output.h's
   order; the stereo pair leaves the map to the server. */
struct pa_channel_map { uint8_t channels; int map[32]; };
struct pa_simple;

/* The server is asked to hold the outputs' 50 ms (sound_host_reserve), so
   a write waits at most that long and the queue's own idle time tells when
   the server ran dry. */

static void *library;
static struct pa_simple *connection;
static int (*write_bytes)(struct pa_simple *, const void *, size_t, int *);
static int (*drain)(struct pa_simple *, int *);
static void (*disconnect)(struct pa_simple *);
/* The time until the last frame written plays, in microseconds; all ones
   on a failure. */
static uint64_t (*latency)(struct pa_simple *, int *);

static int pulse_play(const int16_t *samples, unsigned frames)
{
    return write_bytes(connection, samples, frames * sound_output_channels() * sizeof(*samples), NULL) >= 0;
}

/* The frames written and not played yet, from the server's latency (the
   queue follows the device's clock with it); unknown without the call. */
static unsigned pulse_holding(void)
{
    uint64_t us = latency ? latency(connection, NULL) : ~(uint64_t)0;
    return us < 10000000u ? (unsigned)((unsigned long)us * (sound_output_rate / 1000) / 1000) : sound_host_unknown;
}

static void pulse_finish(int played)
{
    if (played && drain(connection, NULL) < 0)
        fputs("sound: could not drain host output\n", stderr);
    disconnect(connection);
    connection = NULL;
    dlclose(library);
    library = NULL;
}

/* HALO2_PORT_SOUND_PULSE_LIBRARY names another library with the same calls
   to load in its place (the sound test's stand-in). */
const struct sound_sink *sound_pulse_open(void)
{
    static const struct sound_host host = {"pulse", pulse_play, pulse_finish, sound_host_reserve, sound_host_reserve,
                                           pulse_holding};
    const char *path = getenv("HALO2_PORT_SOUND_PULSE_LIBRARY");
    library = dlopen(path && *path ? path : "libpulse-simple.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!library)
        return NULL;
    struct pa_simple *(*connect)(const char *, const char *, enum pulse_direction, const char *,
                                 const char *, const struct pulse_spec *, const struct pa_channel_map *,
                                 const struct pulse_buffer *, int *) = dlsym(library, "pa_simple_new");
    write_bytes = dlsym(library, "pa_simple_write");
    drain = dlsym(library, "pa_simple_drain");
    disconnect = dlsym(library, "pa_simple_free");
    latency = dlsym(library, "pa_simple_get_latency");
    if (connect && write_bytes && drain && disconnect) {
        unsigned channels = sound_output_channels();
        const struct pulse_spec format = {pulse_s16le, sound_output_rate, (uint8_t)channels};
        const struct pulse_buffer buffer = {~0u, sound_host_reserve * channels * sizeof(int16_t), ~0u, ~0u, ~0u};
        const struct pa_channel_map speakers = {6, {1, 2, 3, 7, 5, 6}};
        connection = connect(NULL, "Halo 2", pulse_playback, NULL, "Game sound", &format,
                             channels == 6 ? &speakers : NULL, &buffer, NULL);
        if (connection)
            return sound_host_start(&host);
    }
    dlclose(library);
    library = NULL;
    return NULL;
}
