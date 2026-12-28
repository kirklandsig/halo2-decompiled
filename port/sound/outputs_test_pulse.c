/* Simulates the sound server's client library for test.py by answering
   the calls that pulse.c makes. See outputs_test_host.h for the settings.

   Start at pa_mainloop_iterate. It advances the connection, reports the
   default output's speakers or handles playback requests. As in the real
   library, a request gets no answer until the main loop runs. */
#include "outputs_test_host.h"
#include "pulse_server.h"

struct stand_in_spec { int format; uint32_t rate; uint8_t channels; };
struct stand_in_buffer { uint32_t largest, target, start, request, fragment; };
/* The server's public channel map: a count, then each channel's position. */
struct stand_in_map { uint8_t channels; int map[32]; };
/* What a sink's public description begins with. */
struct stand_in_sink {
    const char *name;
    uint32_t index;
    const char *description;
    struct stand_in_spec spec;
    struct stand_in_map map;
};
typedef void (*stand_in_described)(void *context, const struct stand_in_sink *sink, int last, void *data);
typedef void (*stand_in_told)(void *stream, int good, void *data);

enum { context_connecting = 1, context_ready = 4, context_failed = 5 };
enum { stream_creating = 1, stream_ready = 2, stream_failed = 3 };
enum { no_autospawn = 1 }; /* the connection's flag that the question for the speakers gives, and the output does not */
/* The server asks for more in pieces of so many frames. */
enum { asked_frames = rate / 100 };

static int loop_token, calls_token, operation_token;
static struct {
    int state, asks; /* asks: it is the question's connection, whose steps are listed */
    char name[32];
    stand_in_described answer;
    void *data;
} context;
static struct {
    int state;
    char line[256]; /* what the stream was made with, for the list of calls */
    unsigned long buffer_frames;
    stand_in_told timing, drain; /* the questions that are out */
    void *timing_data, *drain_data;
} stream;

/* ---- The connection: it is ready after a turn of the loop. The question's
   fails for a refused server and for the speakers' setting "fail", and never
   comes for "never"; the output's always comes, and its stream says whether
   there is a device. */

static void log_speaker_query_step(const char *text)
{
    if (context.asks)
        asked(text);
}

void *pa_mainloop_new(void)
{
    memset(&context, 0, sizeof(context));
    memset(&stream, 0, sizeof(stream));
    return &loop_token;
}

void *pa_mainloop_get_api(void *loop)
{
    return loop == &loop_token ? &calls_token : NULL;
}

void *pa_context_new(void *calls, const char *name)
{
    snprintf(context.name, sizeof(context.name), "%s", name);
    return calls == &calls_token ? &context : NULL;
}

int pa_context_connect(void *c, const char *server, int flags, const void *spawn)
{
    char line[96];
    (void)c;
    context.asks = flags == no_autospawn;
    if (context.asks) {
        stall("ask");
        snprintf(line, sizeof(line), "connect %s|%s %d %s", server ? server : "-", context.name, flags,
                 spawn ? "spawn" : "-");
        asked(line);
    } else {
        setup();
    }
    context.state = context_connecting;
    return 0;
}

int pa_context_get_state(void *c)
{
    (void)c;
    return context.state;
}

/* 1 when the connection moved on. */
static int connect_step(void)
{
    const char *setting = context.asks ? speakers_setting() : NULL;
    if (setting && !strcmp(setting, "never"))
        return 0;
    int fails = context.asks && (refused("pulse") || (setting && !strcmp(setting, "fail")));
    context.state = fails ? context_failed : context_ready;
    return 1;
}

void pa_context_disconnect(void *c)
{
    (void)c;
    log_speaker_query_step("disconnect");
}

void pa_context_unref(void *c)
{
    (void)c;
    log_speaker_query_step("context unref");
}

void pa_mainloop_free(void *loop)
{
    log_speaker_query_step(loop == &loop_token ? "loop free" : "loop free (not ours)");
}

void pa_operation_unref(void *operation)
{
    log_speaker_query_step(operation == &operation_token ? "operation unref" : "operation unref (not ours)");
}

/* ---- The question for the speakers: the default sink is described on the
   turn after it is asked, then the end of the list is told. */

void *pa_context_get_sink_info_by_name(void *c, const char *name, stand_in_described answer, void *data)
{
    char line[96];
    (void)c;
    snprintf(line, sizeof(line), "sink %s", name);
    log_speaker_query_step(line);
    context.answer = answer;
    context.data = data;
    return &operation_token;
}

static void describe_sink(void)
{
    const char *setting = speakers_setting();
    struct stand_in_sink sink;
    static const char front_left_and_right[] = "1,2";
    unsigned positions[8];
    memset(&sink, 0, sizeof(sink));
    sink.name = "stand-in";
    sink.description = "stand-in sink";
    sink.spec.format = pulse_s16le;
    sink.spec.rate = rate;
    sink.map.channels = (uint8_t)numbers(setting ? setting : front_left_and_right, positions);
    for (unsigned i = 0; i < sink.map.channels; ++i)
        sink.map.map[i] = (int)positions[i];
    sink.spec.channels = sink.map.channels;
    stand_in_described answer = context.answer;
    context.answer = NULL;
    answer(&context, &sink, 0, context.data);
    answer(&context, NULL, 1, context.data);
}

/* ---- The stream. */

void *pa_stream_new(void *c, const char *name, const struct stand_in_spec *spec, const struct stand_in_map *map)
{
    char positions[96] = "-";
    (void)c;
    if (map) {
        int at = snprintf(positions, sizeof(positions), "map%u", (unsigned)map->channels);
        for (unsigned i = 0; i < map->channels && i < 8 && at > 0 && at < (int)sizeof(positions); ++i)
            at += snprintf(positions + at, sizeof(positions) - (size_t)at, "%c%d", i ? ',' : ':', map->map[i]);
    }
    snprintf(stream.line, sizeof(stream.line), "%s %d %u %u %s", name, spec->format, spec->rate, spec->channels,
             positions);
    frame_bytes = 2 * (spec->channels ? spec->channels : 2);
    return &stream;
}

int pa_stream_connect_playback(void *s, const char *device, const struct stand_in_buffer *buffer, int flags,
                               const void *volume, void *together)
{
    char line[400];
    (void)s;
    snprintf(line, sizeof(line), "play %s|%s|%s %ld %x%s", context.name, device ? device : "-", stream.line,
             buffer ? (long)buffer->target : -1L, (unsigned)flags, volume || together ? " more" : "");
    note(line);
    stream.buffer_frames = buffer && buffer->target != ~0u ? buffer->target / frame_bytes : 2 * rate;
    stream.state = stream_creating;
    return 0;
}

int pa_stream_get_state(void *s)
{
    (void)s;
    return stream.state;
}

/* The bytes the server has asked for: whole pieces that its buffer has room
   for. */
size_t pa_stream_writable_size(void *s)
{
    unsigned long unplayed = ahead(), room = unplayed < stream.buffer_frames ? stream.buffer_frames - unplayed : 0;
    (void)s;
    return room / asked_frames * asked_frames * frame_bytes;
}

int pa_stream_write(void *s, const void *data, size_t bytes, void (*release)(void *), int64_t offset, int seek)
{
    held_up();
    if (s != &stream || release || offset || seek || bytes % frame_bytes || failing() || lost_now())
        return -1;
    ran_dry("dry");
    take(data, (unsigned)(bytes / frame_bytes), 0);
    return 0;
}

void *pa_stream_update_timing_info(void *s, stand_in_told told, void *data)
{
    (void)s;
    stream.timing = told;
    stream.timing_data = data;
    return &operation_token;
}

int pa_stream_get_latency(void *s, uint64_t *us, int *negative)
{
    uint64_t now = port_monotonic_us(), heard = play_end + headset_ms() * 1000;
    (void)s;
    *negative = heard < now;
    *us = heard < now ? now - heard : heard - now;
    return 0;
}

void *pa_stream_drain(void *s, stand_in_told told, void *data)
{
    (void)s;
    stream.drain = told;
    stream.drain_data = data;
    return &operation_token;
}

void pa_stream_unref(void *s)
{
    if (s == &stream && stream.state == stream_ready)
        finish("free");
    stream.state = 0;
}

/* Advances the stream and returns the number of events on this turn.
   Opening the stream counts as one event, whether it succeeds or fails.
   Otherwise each timing or drain callback counts as one. */
static int stream_step(void)
{
    stand_in_told timing = stream.timing, drain = stream.drain;
    if (stream.state == stream_creating) {
        stall("open");
        stream.state = refused("pulse") || still_gone() ? stream_failed : stream_ready;
        if (stream.state == stream_failed)
            finish("refused");
        return 1;
    }
    stream.timing = stream.drain = NULL;
    if (timing)
        timing(&stream, 1, stream.timing_data);
    if (drain) {
        stall("drain");
        drained();
        note("drain");
        drain(&stream, 1, stream.drain_data);
    }
    return !!timing + !!drain;
}

/* Runs one turn of the client library's main loop and returns the number
   of events it handles, or zero if there is no work.
   A connection or stream state change counts as one event. Each callback
   counts as one, so the sink description and the end of the list count
   as two. With WAIT set, an idle ready stream waits for room for another
   piece and counts that as one event. */
int pa_mainloop_iterate(void *loop, int wait, int *result)
{
    int did = 0;
    (void)loop;
    if (result)
        *result = 0;
    if (context.state == context_connecting)
        did = connect_step();
    else if (context.answer) {
        describe_sink();
        did = 2;
    } else if (stream.state)
        did = stream_step();
    if (wait && !did && stream.state == stream_ready) {
        while (!pa_stream_writable_size(&stream))
            sleep_frames(ahead() + asked_frames - stream.buffer_frames);
        did = 1;
    }
    return did;
}
