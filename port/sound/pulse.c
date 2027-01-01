/* The sound server of most Linux desktops (PulseAudio, or PipeWire in its
   place) as an output, stereo or six speakers, and the question to the server
   how many speakers its default device has. The queue's thread has the
   connection (pulse_server.h) and turns the library's main loop itself. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include "output_linux.h"
#include "pulse_server.h"
#include "../runtime/monotonic.h"
#include <stdio.h>

/* The positions the six speakers take in a channel map: the front pair, the
   center, the low frequency, and the rear pair or the side pair. */
enum { pulse_front_left = 1, pulse_front_right = 2, pulse_center = 3, pulse_rear_left = 5, pulse_rear_right = 6,
       pulse_low = 7, pulse_side_left = 10, pulse_side_right = 11 };
/* What a device's public description begins with. */
struct pulse_sink {
    const char *name;
    uint32_t index;
    const char *description;
    struct pulse_spec spec;
    struct pa_channel_map map; /* the library's record goes on: the rest is not read */
};
/* A connection that starts no server where none runs. */
enum { pulse_no_autospawn = 1 };
struct pa_operation;
typedef void sink_told(struct pa_context *, const struct pulse_sink *, int last, void *data);
typedef void stream_told(struct pa_stream *, int good, void *data);

/* The calls that only this output makes. */
static struct {
    struct pa_operation *(*describe_sink)(struct pa_context *, const char *name, sink_told *, void *data);
    struct pa_operation *(*ask_timing)(struct pa_stream *, stream_told *, void *data);
    int (*latency)(struct pa_stream *, uint64_t *us, int *negative);
    struct pa_operation *(*drain)(struct pa_stream *, stream_told *, void *data);
    void (*operation_unref)(struct pa_operation *);
} pulse_output;

static const struct sound_library_call calls[] = {
    {&pulse_output.describe_sink, "pa_context_get_sink_info_by_name"},
    {&pulse_output.ask_timing, "pa_stream_update_timing_info"},
    {&pulse_output.latency, "pa_stream_get_latency"},
    {&pulse_output.drain, "pa_stream_drain"},
    {&pulse_output.operation_unref, "pa_operation_unref"},
};

static void *library;
static int kept; /* 1 after sound_pulse_speakers has tried to load the library. The next load
                    then takes that result, even a failed one (output_linux.h). */
/* A silent server can keep its connection after the device stops.
   Give it as long to make progress as a stalled wave device. */
static struct pulse_server server = {.patience_ms = 2000};
/* When the last frame written will have been played, on the steady clock in
   microseconds; 0 until the server has told it. */
static uint64_t played_at;
/* When the server was asked for it; 0 with no question out. */
static uint64_t asked_at;

/* Loads the library: 1 when it is here with every call. */
static int load(void)
{
    library = sound_load_library("HALO2_PORT_SOUND_PULSE_LIBRARY", PULSE_LIBRARY, library, &kept);
    return library && pulse_look_up_common(library) && sound_load_calls(library, calls, sizeof(calls) / sizeof(calls[0]));
}

static void unload(void)
{
    if (library)
        dlclose(library);
    library = NULL;
}

/* Runs the server loop once without waiting for work.
   Returns true if the loop succeeds and the clock is still before
   END_MS, the deadline in milliseconds. The library's own wait has
   no deadline, so sleep for one millisecond when the loop is idle. */
static int turn_until(uint64_t end_ms)
{
    const struct timespec pause = {0, 1000000};
    int did = pulse_turn(&server, 0);
    if (!did)
        nanosleep(&pause, NULL);
    return did >= 0 && (uint64_t)port_monotonic_ms() < end_ms;
}

/* ---- The question to the server: which speakers has its default device, its
   "sink"? The question starts no server, and gives up after a second:
   sound_host_silent if the connection or the speaker query is still
   incomplete when the time runs out. */
enum { pulse_patience_ms = 1000 };
struct sink_answer { int done; unsigned speakers; };

static int has(const struct pa_channel_map *map, int position)
{
    for (unsigned i = 0; i < map->channels && i < sizeof(map->map) / sizeof(map->map[0]); ++i)
        if (map->map[i] == position)
            return 1;
    return 0;
}

/* Records whether the sink's speaker map qualifies for six-channel or stereo output.
   Six requires the front pair, the center, the low frequency channel and a
   rear or side pair. A call with LAST set ends the list or reports failure. */
static void sink_described(struct pa_context *context, const struct pulse_sink *sink, int last, void *data)
{
    struct sink_answer *answer = data;
    (void)context;
    if (!last && sink) {
        const struct pa_channel_map *map = &sink->map;
        int rear = (has(map, pulse_rear_left) && has(map, pulse_rear_right)) ||
                   (has(map, pulse_side_left) && has(map, pulse_side_right));
        answer->speakers = has(map, pulse_front_left) && has(map, pulse_front_right) && has(map, pulse_center) &&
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
    int going = pulse_seek(&server, pulse_no_autospawn);
    while (going && pulse.context_state(server.connection) != pulse_connected)
        going = turn_until(end);
    struct pa_operation *asking = going ? pulse_output.describe_sink(server.connection, "@DEFAULT_SINK@", sink_described, &answer) : NULL;
    while (asking && !answer.done && turn_until(end))
        ;
    int silent = !answer.done && (uint64_t)port_monotonic_ms() >= end;
    if (asking)
        pulse_output.operation_unref(asking);
    pulse_leave(&server);
    return answer.done ? answer.speakers : silent ? sound_host_silent : 0;
}

/* ---- The output. The server is asked to hold the outputs' 100 ms
   (sound_host_reserve). The queue uses its own idle time to estimate
   when the server ran dry. */

/* Takes the server's answer to ask_timing. If the update and latency
   calls succeed, sets PLAYED_AT, when the last frame should finish.
   Clears ASKED_AT either way, so the next query can go out.
   PLAYED_AT is the time of the request plus the reported delay.
   A negative delay counts as zero. The delay
   applies then or shortly afterward, but the answer may wait until a write
   or the final drain runs the loop. The library's estimate between answers
   can drift by tens of milliseconds when the server takes large groups
   of frames, as PipeWire does. */
static void timing_told(struct pa_stream *playing, int good, void *unused)
{
    uint64_t us;
    int negative_latency;
    (void)unused;
    if (good && pulse_output.latency(playing, &us, &negative_latency) >= 0)
        played_at = asked_at + (negative_latency ? 0 : us);
    asked_at = 0;
}

static void ask_timing(void)
{
    asked_at = port_monotonic_us();
    struct pa_operation *asking = pulse_output.ask_timing(server.stream, timing_told, NULL);
    if (asking)
        pulse_output.operation_unref(asking);
    else
        asked_at = 0;
}

static int pulse_play(const int16_t *samples, unsigned frames)
{
    if (!server.stream || !pulse_write(&server, samples, frames * sound_output_channels() * sizeof(*samples)))
        return 0; /* with no server yet the queue looks for one */
    if (played_at)
        played_at += frames * 1000ull / (sound_output_rate / 1000);
    if (!asked_at)
        ask_timing();
    return pulse_send(&server);
}

/* Returns the estimated playback delay in frames (the queue follows
   the device's clock with it). Until the first usable timing
   answer it returns sound_host_unknown. */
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
    if (!server.stream)
        return; /* A waiting queue still needs the library saved by the speaker query. */
    if (played) {
        int done = 0;
        struct pa_operation *waiting = pulse_output.drain(server.stream, all_played, &done);
        struct pulse_patience patience = pulse_patience_begins();
        while (waiting && !done && pulse_look(&server, &patience) >= 0)
            ;
        if (waiting)
            pulse_output.operation_unref(waiting);
        if (done <= 0)
            fputs("sound: could not drain host output\n", stderr);
    }
    pulse_leave(&server);
    unload();
}

const struct sound_host sound_pulse_host = {"pulse", pulse_play, pulse_finish, 1, sound_host_reserve, pulse_holding};

/* Makes the stream on a server that has answered, and waits until it can
   play. Six speakers name their positions in output.h's order; the pair
   leaves them to the server. */
static int start_stream(void)
{
    unsigned channels = sound_output_channels();
    const struct pulse_spec format = {pulse_s16le, sound_output_rate, (uint8_t)channels};
    const struct pulse_buffer buffer = {~0u, sound_host_reserve * channels * sizeof(int16_t), ~0u, ~0u, ~0u};
    const struct pa_channel_map speakers = {6, {pulse_front_left, pulse_front_right, pulse_center, pulse_low,
                                                pulse_rear_left, pulse_rear_right}};
    played_at = asked_at = 0;
    server.stream = pulse.stream_new(server.connection, "Game sound", &format, channels == 6 ? &speakers : NULL);
    return server.stream && pulse.stream_play(server.stream, NULL, &buffer, pulse_adjust_latency, NULL, NULL) >= 0 &&
           pulse_await_stream(&server);
}

int sound_pulse_open(void)
{
    int usable = load();
    if (usable && pulse_reach(&server) && start_stream())
        return 1;
    pulse_leave(&server);
    unload();
    return usable ? 0 : -1;
}
