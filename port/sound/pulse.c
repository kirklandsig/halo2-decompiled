/* The sound server of most Linux desktops (PulseAudio, or PipeWire in its
   place) as an output, stereo or six speakers, through the library's simple
   calls, and the question to the server how many speakers its default device
   has. The library is loaded when it is asked for. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include "output_linux.h"
#include "../runtime/monotonic.h"
#include <stddef.h>
#include <stdio.h>

/* The library's public numbers and records, as far as they are used here:
   playback, and signed little-endian samples of 16 bits. */
enum pulse_direction { pulse_playback = 1 };
enum pulse_format { pulse_s16le = 3 };
struct pulse_spec { enum pulse_format format; uint32_t rate; uint8_t channels; };
/* A buffer, in bytes: the most it holds, how full the server keeps it, the
   fill at which playback starts, the least request and a recording's piece.
   All ones leaves a field to the server. */
struct pulse_buffer { uint32_t largest, target, start, request, fragment; };
/* A channel map: how many channels, then each one's position. */
struct pa_channel_map { uint8_t channels; int map[32]; };
enum { pulse_front_left = 1, pulse_front_right = 2, pulse_centre = 3, pulse_rear_left = 5, pulse_rear_right = 6,
       pulse_low = 7, pulse_side_left = 10, pulse_side_right = 11 };
struct pa_simple;

static void *library;
static struct pa_simple *connection;

static int kept; /* the question loaded the library, or could not: the open takes that (output_linux.h) */

static int (*write_bytes)(struct pa_simple *, const void *, size_t, int *);
static int (*drain)(struct pa_simple *, int *);
static void (*disconnect)(struct pa_simple *);
/* The microseconds until the last frame written plays; all ones on a failure. */
static uint64_t (*latency)(struct pa_simple *, int *);

static int pulse_play(const int16_t *samples, unsigned frames)
{
    if (!connection)
        return 0; /* no server yet: the queue looks for one */
    return write_bytes(connection, samples, frames * sound_output_channels() * sizeof(*samples), NULL) >= 0;
}

/* The frames written and not played yet, by the server's latency: the queue
   follows the device's clock with them. Unknown without the call, or when it
   fails. */
static unsigned pulse_holding(void)
{
    uint64_t us = latency ? latency(connection, NULL) : ~(uint64_t)0;
    return us < 10000000u ? (unsigned)((unsigned long)us * (sound_output_rate / 1000) / 1000) : sound_host_unknown;
}

static void pulse_finish(int played)
{
    if (!connection)
        return;
    if (played && drain(connection, NULL) < 0)
        fputs("sound: could not drain host output\n", stderr);
    disconnect(connection);
    connection = NULL;
    dlclose(library);
    library = NULL;
}

/* ---- The question to the server: which speakers has its default device?
   The simple calls cannot ask it. They come with the server's main library,
   whose calls the same handle finds. The question connects to the server,
   without starting one for it, and asks for the description of the default
   device, its "sink". The answers come as the question turns the library's
   loop, a millisecond apart and for pulse_patience_ms at most. */
enum { pulse_no_autospawn = 1 };
enum { pulse_ready = 4, pulse_failed = 5, pulse_ended = 6 }; /* a connection's states */
enum { pulse_patience_ms = 1000 };
struct pulse_sink {
    const char *name;
    uint32_t index;
    const char *description;
    struct pulse_spec spec;
    struct pa_channel_map map; /* the library's record goes on: the rest is not read */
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

/* The server's answer, as the loop turns: one call with the sink, then one
   with LAST set, which ends the list or tells of a failure. A device has the
   six speakers with the front pair, the centre, the low frequency, and a rear
   or a side pair. */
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

unsigned sound_pulse_speakers(void)
{
    void *client = library = sound_load_library("HALO2_PORT_SOUND_PULSE_LIBRARY", "libpulse-simple.so.0", library, &kept);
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
    int silent = 0;
    struct pa_mainloop *loop = NULL;
    if (loop_new && loop_calls && loop_turn && loop_free && context_new && connect && state && describe &&
        operation_unref && disconnect_context && context_unref && (loop = loop_new()) != NULL) {
        struct pa_context *context = context_new(loop_calls(loop), "Halo 2");
        struct pa_operation *asking = NULL;
        if (context && connect(context, NULL, pulse_no_autospawn, NULL) >= 0) {
            const struct timespec pause = {0, 1000000};
            uint64_t until = port_monotonic_ms() + pulse_patience_ms;
            while (!answer.done && !(silent = (uint64_t)port_monotonic_ms() >= until)) {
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
    return answer.done ? answer.speakers : silent ? sound_host_silent : 0;
}

const struct sound_host sound_pulse_host = {"pulse", pulse_play, pulse_finish, sound_host_reserve, sound_host_reserve,
                                            pulse_holding};

/* The server is asked to hold sound_host_reserve, 100 ms. A write waits so
   long at most, and a queue that had nothing to give for longer knows that
   the server ran dry. */
int sound_pulse_open(void)
{
    library = sound_load_library("HALO2_PORT_SOUND_PULSE_LIBRARY", "libpulse-simple.so.0", library, &kept);
    if (!library)
        return -1;
    struct pa_simple *(*connect)(const char *, const char *, enum pulse_direction, const char *,
                                 const char *, const struct pulse_spec *, const struct pa_channel_map *,
                                 const struct pulse_buffer *, int *) = dlsym(library, "pa_simple_new");
    write_bytes = dlsym(library, "pa_simple_write");
    drain = dlsym(library, "pa_simple_drain");
    disconnect = dlsym(library, "pa_simple_free");
    latency = dlsym(library, "pa_simple_get_latency");
    int usable = connect && write_bytes && drain && disconnect;
    if (usable) {
        unsigned channels = sound_output_channels();
        const struct pulse_spec format = {pulse_s16le, sound_output_rate, (uint8_t)channels};
        const struct pulse_buffer buffer = {~0u, sound_host_reserve * channels * sizeof(int16_t), ~0u, ~0u, ~0u};
        /* output.h's order. The stereo pair leaves the map to the server */
        const struct pa_channel_map speakers = {6, {pulse_front_left, pulse_front_right, pulse_centre, pulse_low,
                                                    pulse_rear_left, pulse_rear_right}};
        connection = connect(NULL, "Halo 2", pulse_playback, NULL, "Game sound", &format,
                             channels == 6 ? &speakers : NULL, &buffer, NULL);
        if (connection)
            return 1;
    }
    dlclose(library);
    library = NULL;
    return usable ? 0 : -1;
}
