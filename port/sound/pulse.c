/* Optional playback (stereo, or six speakers) through the dynamically
   loaded PulseAudio simple library, and the question to the server about
   its default device's speakers. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include <dlfcn.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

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

/* The library is loaded once a device: the question to the server, asked
   just before the open (output.c), keeps what it loaded, or that it could
   not load it, for the open. HALO2_PORT_SOUND_PULSE_LIBRARY names another
   library with the same calls to load in its place (the sound test's
   stand-in). */
static int kept;

static void *load(void)
{
    const char *path = getenv("HALO2_PORT_SOUND_PULSE_LIBRARY");
    if (kept) {
        kept = 0;
        return library;
    }
    return dlopen(path && *path ? path : "libpulse-simple.so.0", RTLD_NOW | RTLD_LOCAL);
}
static int (*write_bytes)(struct pa_simple *, const void *, size_t, int *);
static int (*drain)(struct pa_simple *, int *);
static void (*disconnect)(struct pa_simple *);
/* The time until the last frame written plays, in microseconds; all ones
   on a failure. */
static uint64_t (*latency)(struct pa_simple *, int *);

static struct pa_simple *(*connect_stream)(const char *, const char *, enum pulse_direction, const char *,
                                           const char *, const struct pulse_spec *, const struct pa_channel_map *,
                                           const struct pulse_buffer *, int *);

/* A stream on the server's default device; 0 when the server is not there
   or refuses it. */
static int pulse_connect(void)
{
    unsigned channels = sound_output_channels();
    const struct pulse_spec format = {pulse_s16le, sound_output_rate, (uint8_t)channels};
    const struct pulse_buffer buffer = {~0u, sound_host_reserve * channels * sizeof(int16_t), ~0u, ~0u, ~0u};
    const struct pa_channel_map speakers = {6, {1, 2, 3, 7, 5, 6}};
    connection = connect_stream(NULL, "Halo 2", pulse_playback, NULL, "Game sound", &format,
                                channels == 6 ? &speakers : NULL, &buffer, NULL);
    return connection != NULL;
}

/* A write fails for good when the server has ended the stream: it ended
   itself or was started again (an update, a fault, a new session), or its
   device went with no other to move the stream to. The stream is let go
   and a new one asked for every second (host_output.h). */
static int pulse_play(const int16_t *samples, unsigned frames)
{
    if (!connection) {
        if (!sound_host_device_due() || !pulse_connect())
            return sound_host_lost;
        sound_host_device_back("pulse");
    }
    if (write_bytes(connection, samples, frames * sound_output_channels() * sizeof(*samples), NULL) >= 0)
        return 1;
    disconnect(connection);
    connection = NULL;
    sound_host_device_lost("pulse");
    return sound_host_lost;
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
    if (connection) {
        if (played && drain(connection, NULL) < 0)
            fputs("sound: could not drain host output\n", stderr);
        disconnect(connection);
        connection = NULL;
    }
    dlclose(library);
    library = NULL;
}

/* ---- The question to the server: what speakers its default device (its
   default sink) has. The simple library loads the server's main client
   library, and the same handle finds that library's calls too: a main
   loop the question turns itself, a context connected to the server
   (never starting a server for it: flag 1), and the description of the
   sink the server names "@DEFAULT_SINK@", read from the public description's
   first fields. The loop is turned without waiting, a millisecond apart,
   for at most pulse_patience_ms. */
enum { pulse_no_autospawn = 1, pulse_ready = 4, pulse_failed = 5, pulse_ended = 6 };
enum { pulse_patience_ms = 1000 };
/* The positions the six speakers take in the public channel map (above):
   the front pair, the centre, the low frequency, and the rear pair or the
   side pair (10 and 11). */
enum { pulse_front_left = 1, pulse_front_right = 2, pulse_centre = 3, pulse_rear_left = 5, pulse_rear_right = 6,
       pulse_low = 7, pulse_side_left = 10, pulse_side_right = 11 };
struct pulse_sink {
    const char *name;
    uint32_t index;
    const char *description;
    struct pulse_spec spec;
    struct pa_channel_map map; /* the fields after it are not read */
};
struct pa_mainloop;
struct pa_mainloop_api;
struct pa_context;
struct pa_operation;
struct sink_answer { int done; unsigned speakers; };

static int has(const struct pa_channel_map *map, int position)
{
    for (unsigned i = 0; i < map->channels && i < 32; ++i)
        if (map->map[i] == position)
            return 1;
    return 0;
}

/* The server's answer, given while the loop turns: the sink, then a call
   that says the list has ended (or failed). */
static void sink_described(struct pa_context *context, const struct pulse_sink *sink, int last, void *data)
{
    struct sink_answer *answer = data;
    (void)context;
    if (!last && sink) {
        const struct pa_channel_map *map = &sink->map;
        int rear = (has(map, pulse_rear_left) && has(map, pulse_rear_right)) ||
                   (has(map, pulse_side_left) && has(map, pulse_side_right));
        answer->speakers = has(map, pulse_front_left) && has(map, pulse_front_right) && has(map, pulse_centre) &&
                           has(map, pulse_low) && rear ? 6 : 2;
    }
    if (last)
        answer->done = 1;
}

static uint64_t pulse_now_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000u + (unsigned long)(now.tv_nsec / 1000000);
}

unsigned sound_pulse_speakers(void)
{
    void *client = library = load();
    kept = 1;
    if (!client)
        return 0;
    struct pa_mainloop *(*loop_new)(void) = dlsym(client, "pa_mainloop_new");
    struct pa_mainloop_api *(*loop_calls)(struct pa_mainloop *) = dlsym(client, "pa_mainloop_get_api");
    int (*loop_turn)(struct pa_mainloop *, int, int *) = dlsym(client, "pa_mainloop_iterate");
    void (*loop_free)(struct pa_mainloop *) = dlsym(client, "pa_mainloop_free");
    struct pa_context *(*context_new)(struct pa_mainloop_api *, const char *) = dlsym(client, "pa_context_new");
    int (*connect)(struct pa_context *, const char *, int, const void *) = dlsym(client, "pa_context_connect");
    int (*state)(struct pa_context *) = dlsym(client, "pa_context_get_state");
    struct pa_operation *(*describe)(struct pa_context *, const char *,
                                     void (*)(struct pa_context *, const struct pulse_sink *, int, void *),
                                     void *) = dlsym(client, "pa_context_get_sink_info_by_name");
    void (*operation_unref)(struct pa_operation *) = dlsym(client, "pa_operation_unref");
    void (*disconnect_context)(struct pa_context *) = dlsym(client, "pa_context_disconnect");
    void (*context_unref)(struct pa_context *) = dlsym(client, "pa_context_unref");
    struct sink_answer answer = {0, 0};
    struct pa_mainloop *loop = NULL;
    if (loop_new && loop_calls && loop_turn && loop_free && context_new && connect && state && describe &&
        operation_unref && disconnect_context && context_unref && (loop = loop_new()) != NULL) {
        struct pa_context *context = context_new(loop_calls(loop), "Halo 2");
        struct pa_operation *asking = NULL;
        if (context && connect(context, NULL, pulse_no_autospawn, NULL) >= 0) {
            const struct timespec pause = {0, 1000000};
            uint64_t until = pulse_now_ms() + pulse_patience_ms;
            while (!answer.done && pulse_now_ms() < until) {
                int now = state(context);
                if (now == pulse_failed || now == pulse_ended)
                    break;
                if (now == pulse_ready && !asking &&
                    !(asking = describe(context, "@DEFAULT_SINK@", sink_described, &answer)))
                    break;
                int turned = loop_turn(loop, 0, NULL);
                if (turned < 0)
                    break;
                if (!turned && !answer.done)
                    nanosleep(&pause, NULL);
            }
        }
        if (asking)
            operation_unref(asking);
        if (context) {
            disconnect_context(context);
            context_unref(context);
        }
        loop_free(loop);
    }
    return answer.done ? answer.speakers : 0;
}

const struct sound_sink *sound_pulse_open(void)
{
    static const struct sound_host host = {"pulse", pulse_play, pulse_finish, sound_host_reserve, sound_host_reserve,
                                           pulse_holding};
    library = load();
    if (!library)
        return NULL;
    connect_stream = dlsym(library, "pa_simple_new");
    write_bytes = dlsym(library, "pa_simple_write");
    drain = dlsym(library, "pa_simple_drain");
    disconnect = dlsym(library, "pa_simple_free");
    latency = dlsym(library, "pa_simple_get_latency");
    if (connect_stream && write_bytes && drain && disconnect && pulse_connect())
        return sound_host_start(&host);
    dlclose(library);
    library = NULL;
    return NULL;
}
