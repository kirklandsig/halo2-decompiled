/* The sound server of most Linux desktops (PulseAudio, or PipeWire in its
   place) as an output, stereo or six speakers, and the question to the server
   how many speakers its default device has. Its client library is loaded when
   it is asked for. The queue's thread turns the library's main loop itself, so
   the library has no thread of its own. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include "output_linux.h"
#include "../runtime/monotonic.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* Signed little-endian samples in the library's public interface. */
enum pulse_format { pulse_s16le = 3 };
struct pulse_spec { enum pulse_format format; uint32_t rate; uint8_t channels; };
/* A buffer, in bytes: the most it holds, how full the server keeps it, the
   fill at which playback starts, the least request and a recording's piece.
   All ones leaves a field to the server. */
struct pulse_buffer { uint32_t largest, target, start, request, fragment; };
/* A channel map: how many channels, then each one's position. */
struct pa_channel_map { uint8_t channels; int map[32]; };
/* The positions the six speakers take in it: the front pair, the centre,
   the low frequency, and the rear pair or the side pair. */
enum { pulse_front_left = 1, pulse_front_right = 2, pulse_centre = 3, pulse_rear_left = 5, pulse_rear_right = 6,
       pulse_low = 7, pulse_side_left = 10, pulse_side_right = 11 };
/* What a device's public description begins with. */
struct pulse_sink {
    const char *name;
    uint32_t index;
    const char *description;
    struct pulse_spec spec;
    struct pa_channel_map map; /* the library's record goes on: the rest is not read */
};
/* How far a connection and a stream are; every greater value is an end. */
enum { pulse_connected = 4, pulse_playable = 2 };
/* A connection that starts no server where none runs. */
enum { pulse_no_autospawn = 1 };
/* The target fill counts the device's own buffer too. */
enum { pulse_adjust_latency = 0x2000 };

struct pa_mainloop;
struct pa_mainloop_api;
struct pa_context;
struct pa_operation;
struct pa_stream;
typedef void sink_told(struct pa_context *, const struct pulse_sink *, int last, void *data);
typedef void stream_told(struct pa_stream *, int good, void *data);

static struct {
    struct pa_mainloop *(*loop_new)(void);
    struct pa_mainloop_api *(*loop_calls)(struct pa_mainloop *);
    int (*loop_turn)(struct pa_mainloop *, int wait, int *result);
    void (*loop_free)(struct pa_mainloop *);
    struct pa_context *(*context_new)(struct pa_mainloop_api *, const char *name);
    int (*context_connect)(struct pa_context *, const char *server, int flags, const void *spawn);
    int (*context_state)(struct pa_context *);
    struct pa_operation *(*describe_sink)(struct pa_context *, const char *name, sink_told *, void *data);
    void (*context_disconnect)(struct pa_context *);
    void (*context_unref)(struct pa_context *);
    struct pa_stream *(*stream_new)(struct pa_context *, const char *name, const struct pulse_spec *,
                                    const struct pa_channel_map *);
    int (*stream_connect)(struct pa_stream *, const char *device, const struct pulse_buffer *, int flags,
                          const void *volume, struct pa_stream *together);
    int (*stream_state)(struct pa_stream *);
    size_t (*stream_room)(struct pa_stream *);
    int (*stream_write)(struct pa_stream *, const void *, size_t, void (*release)(void *), int64_t offset, int seek);
    struct pa_operation *(*stream_ask_timing)(struct pa_stream *, stream_told *, void *data);
    int (*stream_latency)(struct pa_stream *, uint64_t *us, int *negative);
    struct pa_operation *(*stream_drain)(struct pa_stream *, stream_told *, void *data);
    void (*stream_unref)(struct pa_stream *);
    void (*operation_unref)(struct pa_operation *);
} pulse;

static const struct { void *call; const char *name; } calls[] = {
    {&pulse.loop_new, "pa_mainloop_new"}, {&pulse.loop_calls, "pa_mainloop_get_api"},
    {&pulse.loop_turn, "pa_mainloop_iterate"}, {&pulse.loop_free, "pa_mainloop_free"},
    {&pulse.context_new, "pa_context_new"}, {&pulse.context_connect, "pa_context_connect"},
    {&pulse.context_state, "pa_context_get_state"}, {&pulse.describe_sink, "pa_context_get_sink_info_by_name"},
    {&pulse.context_disconnect, "pa_context_disconnect"}, {&pulse.context_unref, "pa_context_unref"},
    {&pulse.stream_new, "pa_stream_new"}, {&pulse.stream_connect, "pa_stream_connect_playback"},
    {&pulse.stream_state, "pa_stream_get_state"}, {&pulse.stream_room, "pa_stream_writable_size"},
    {&pulse.stream_write, "pa_stream_write"}, {&pulse.stream_ask_timing, "pa_stream_update_timing_info"},
    {&pulse.stream_latency, "pa_stream_get_latency"}, {&pulse.stream_drain, "pa_stream_drain"},
    {&pulse.stream_unref, "pa_stream_unref"}, {&pulse.operation_unref, "pa_operation_unref"},
};

static void *library;
static int kept; /* the question loaded the library, or could not: the open takes that (output_linux.h) */
static struct pa_mainloop *loop;
static struct pa_context *connection;
static struct pa_stream *stream;
/* When the last frame written will have been played, on the steady clock in
   microseconds; 0 until the server has told it. */
static uint64_t played_at;
/* When the server was asked for it; 0 with no question out. */
static uint64_t asked_at;

/* Loads the library: 1 when it is here with every call. */
static int load(void)
{
    library = sound_load_library("HALO2_PORT_SOUND_PULSE_LIBRARY", "libpulse.so.0", library, &kept);
    for (unsigned i = 0; library && i < sizeof(calls) / sizeof(calls[0]); ++i) {
        void *found = dlsym(library, calls[i].name);
        if (!found)
            return 0;
        memcpy(calls[i].call, &found, sizeof(found));
    }
    return library != NULL;
}

static void unload(void)
{
    if (library)
        dlclose(library);
    library = NULL;
}

/* One turn of the library's main loop, which sends what was written and
   makes the calls that the server's words ask for: how many things it did.
   With WAIT it lasts until there is one. Below 0 the connection, or the
   stream on it, is over. */
static int turn(int wait)
{
    int did = pulse.loop_turn(loop, wait, NULL);
    if (pulse.context_state(connection) > pulse_connected || (stream && pulse.stream_state(stream) > pulse_playable))
        return -1;
    return did;
}

/* The same for a wait that ends at a time (in milliseconds): 0 when it is
   over. The library's own wait has no end to set, so this one looks a
   millisecond apart. */
static int turn_until(uint64_t end_ms)
{
    const struct timespec pause = {0, 1000000};
    int did = turn(0);
    if (!did)
        nanosleep(&pause, NULL);
    return did >= 0 && (uint64_t)port_monotonic_ms() < end_ms;
}

static void leave_server(void)
{
    if (stream)
        pulse.stream_unref(stream);
    if (connection) {
        pulse.context_disconnect(connection);
        pulse.context_unref(connection);
    }
    if (loop)
        pulse.loop_free(loop);
    stream = NULL;
    connection = NULL;
    loop = NULL;
}

/* Starts to connect to the user's server; 0 when that fails at once. */
static int seek_server(int flags)
{
    loop = pulse.loop_new();
    connection = loop ? pulse.context_new(pulse.loop_calls(loop), "Halo 2") : NULL;
    return connection && pulse.context_connect(connection, NULL, flags, NULL) >= 0;
}

/* ---- The question to the server: which speakers has its default device, its
   "sink"? The question starts no server, and gives up after a second:
   sound_host_silent, where the server said nothing in that time. */
enum { pulse_patience_ms = 1000 };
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
    struct sink_answer answer = {0, 0};
    int usable = load();
    kept = 1;
    if (!usable)
        return 0;
    uint64_t end = port_monotonic_ms() + pulse_patience_ms;
    int going = seek_server(pulse_no_autospawn);
    while (going && pulse.context_state(connection) != pulse_connected)
        going = turn_until(end);
    struct pa_operation *asking = going ? pulse.describe_sink(connection, "@DEFAULT_SINK@", sink_described, &answer) : NULL;
    while (asking && !answer.done && turn_until(end))
        ;
    int silent = !answer.done && (uint64_t)port_monotonic_ms() >= end;
    if (asking)
        pulse.operation_unref(asking);
    leave_server();
    return answer.done ? answer.speakers : silent ? sound_host_silent : 0;
}

/* ---- The output. The server is asked to hold the outputs' 100 ms
   (sound_host_reserve), so a write waits at most that long and the queue's
   own idle time tells when the server ran dry. */

/* The server has told how long the frames written take to play. That was so
   when it was asked, or very soon after: the answer may have lain here since,
   as the loop turns only during a write. The library's own reckoning between
   two answers is not used: it wanders by tens of milliseconds with a server
   that takes its frames in large pieces, as PipeWire does. */
static void timing_told(struct pa_stream *playing, int good, void *unused)
{
    uint64_t us;
    int early;
    (void)unused;
    if (good && pulse.stream_latency(playing, &us, &early) >= 0)
        played_at = asked_at + (early ? 0 : us);
    asked_at = 0;
}

static void ask_timing(void)
{
    asked_at = port_monotonic_us();
    struct pa_operation *asking = pulse.stream_ask_timing(stream, timing_told, NULL);
    if (asking)
        pulse.operation_unref(asking);
    else
        asked_at = 0;
}

static int pulse_play(const int16_t *samples, unsigned frames)
{
    const char *next = (const char *)samples;
    size_t left = frames * sound_output_channels() * sizeof(*samples);
    if (!stream)
        return 0; /* no server yet: the queue looks for one */
    while (left) {
        size_t room = pulse.stream_room(stream), part = room < left ? room : left;
        if (!part) {
            if (turn(1) < 0)
                return 0;
            continue;
        }
        if (pulse.stream_write(stream, next, part, NULL, 0, 0) < 0)
            return 0;
        next += part;
        left -= part;
    }
    if (played_at)
        played_at += frames * 1000ull / (sound_output_rate / 1000);
    if (!asked_at)
        ask_timing();
    int did;
    while ((did = turn(0)) > 0)
        ;
    return did == 0;
}

/* The frames written and not played yet (the queue follows the device's
   clock with it). */
static unsigned pulse_holding(void)
{
    uint64_t now = port_monotonic_us();
    if (!played_at)
        return sound_host_unknown;
    return played_at > now ? (unsigned)((played_at - now) * (sound_output_rate / 1000) / 1000) : 0;
}

static void all_played(struct pa_stream *playing, int good, void *done)
{
    (void)playing;
    *(int *)done = good ? 1 : -1;
}

static void pulse_finish(int played)
{
    if (stream && played) {
        int done = 0;
        struct pa_operation *waiting = pulse.stream_drain(stream, all_played, &done);
        while (waiting && !done && turn(1) >= 0)
            ;
        if (waiting)
            pulse.operation_unref(waiting);
        if (done <= 0)
            fputs("sound: could not drain host output\n", stderr);
    }
    leave_server();
    unload();
}

const struct sound_host sound_pulse_host = {"pulse", pulse_play, pulse_finish, sound_host_reserve, sound_host_reserve,
                                            pulse_holding};

/* Makes the stream on a server that has answered, and waits until it can
   play. Six speakers name their positions in output.h's order; the pair
   leaves them to the server. */
static int start_stream(void)
{
    unsigned channels = sound_output_channels();
    const struct pulse_spec format = {pulse_s16le, sound_output_rate, (uint8_t)channels};
    const struct pulse_buffer buffer = {~0u, sound_host_reserve * channels * sizeof(int16_t), ~0u, ~0u, ~0u};
    const struct pa_channel_map speakers = {6, {pulse_front_left, pulse_front_right, pulse_centre, pulse_low,
                                                pulse_rear_left, pulse_rear_right}};
    played_at = asked_at = 0;
    stream = pulse.stream_new(connection, "Game sound", &format, channels == 6 ? &speakers : NULL);
    if (!stream || pulse.stream_connect(stream, NULL, &buffer, pulse_adjust_latency, NULL, NULL) < 0)
        return 0;
    while (pulse.stream_state(stream) != pulse_playable)
        if (turn(1) < 0)
            return 0;
    return 1;
}

int sound_pulse_open(void)
{
    int usable = load(), going = usable && seek_server(0);
    while (going && pulse.context_state(connection) != pulse_connected)
        going = turn(1) >= 0;
    if (going && start_stream())
        return 1;
    leave_server();
    unload();
    return usable ? 0 : -1;
}
