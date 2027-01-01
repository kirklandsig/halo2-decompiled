/* Simulates the sound server's client library for test.py by answering
   the calls that pulse.c makes. See outputs_test_host.h for the settings.

   Start at pa_mainloop_iterate. It advances the connection, reports the
   default output's speakers or handles playback requests. As in the real
   library, a request gets no answer until the main loop runs. */
#include "outputs_test_host.h"
#ifdef SOUND_SEARCH
extern int reject_write, stop_playing;
void heard(const int16_t *, unsigned, unsigned, int);
#endif
#include "pulse_server.h"

/* A sink is a playback device. The server describes it with these fields first. */
struct stand_in_sink {
    const char *name;
    uint32_t index;
    const char *description;
    struct pulse_spec spec;
    struct pa_channel_map map;
};
typedef void (*stand_in_described)(void *context, const struct stand_in_sink *sink, int last, void *data);
typedef void (*stand_in_told)(void *stream, int good, void *data);

enum { context_connecting = 1, context_failed = 5 };
enum { stream_none = 0, stream_creating = 1, stream_failed = 3 };
enum { no_autospawn = 1 }; /* the connection's flag that the question for the speakers gives, and the output does not */
/* The server requests multiples of 10 ms and defaults to a two-second buffer. */
enum { asked_frames = rate / 100, default_buffer_frames = 2 * rate };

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
#ifdef SOUND_SEARCH
    unsigned turns_without_room;
#endif
    stand_in_told timing, drain; /* the questions that are out */
    void *timing_data, *drain_data;
} stream;

/* ---- The connection. A successful connection is ready after one turn of the main loop. There are
   two kinds. The speaker query's connection (context.asks) gets no answer
   when SOUND_STAND_IN_SPEAKERS is "never". Otherwise it fails when the
   server is refused or SOUND_STAND_IN_SPEAKERS is "fail". The output's
   connection always succeeds, and its stream says whether there is a device. */

static void log_if_query(const char *text)
{
    if (context.asks)
        log_speaker_step(text);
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
        log_speaker_step(line);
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

/* Answers a connection that is waiting. Returns 1 when it became ready or
   failed, or 0 when the server gives no answer. */
static int connect_step(void)
{
    const char *setting = context.asks ? speakers_setting() : NULL;
    if (setting && !strcmp(setting, "never"))
        return 0;
    int fails = context.asks && (refused("pulse") || (setting && !strcmp(setting, "fail")));
    context.state = fails ? context_failed : pulse_connected;
    return 1;
}

void pa_context_disconnect(void *c)
{
    (void)c;
    log_if_query("disconnect");
}

void pa_context_unref(void *c)
{
    (void)c;
    log_if_query("context unref");
}

void pa_mainloop_free(void *loop)
{
    log_if_query(loop == &loop_token ? "loop free" : "loop free (not ours)");
}

void pa_operation_unref(void *operation)
{
    log_if_query(operation == &operation_token ? "operation unref" : "operation unref (not ours)");
}

/* ---- The question for the speakers: the default sink is described on the
   turn after it is asked, then the end of the list is told. */

void *pa_context_get_sink_info_by_name(void *c, const char *name, stand_in_described answer, void *data)
{
    char line[96];
    (void)c;
    snprintf(line, sizeof(line), "sink %s", name);
    log_if_query(line);
    context.answer = answer;
    context.data = data;
    return &operation_token;
}

static void describe_sink(void)
{
    const char *setting = speakers_setting();
    struct stand_in_sink sink;
    static const char front_left_and_right[] = "1,2";
    unsigned positions[max_speaker_positions];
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

void *pa_stream_new(void *c, const char *name, const struct pulse_spec *spec, const struct pa_channel_map *map)
{
    char positions[96] = "-";
    (void)c;
    if (map) {
        int at = snprintf(positions, sizeof(positions), "map%u", (unsigned)map->channels);
        for (unsigned i = 0; i < map->channels && i < max_speaker_positions && at > 0 && at < (int)sizeof(positions); ++i)
            at += snprintf(positions + at, sizeof(positions) - (size_t)at, "%c%d", i ? ',' : ':', map->map[i]);
    }
    snprintf(stream.line, sizeof(stream.line), "%s %d %u %u %s", name, spec->format, spec->rate, spec->channels,
             positions);
    frame_bytes = 2 * (spec->channels ? spec->channels : 2);
    return &stream;
}

int pa_stream_connect_playback(void *s, const char *device, const struct pulse_buffer *buffer, int flags,
                               const void *volume, void *together)
{
    char line[400];
    (void)s;
    snprintf(line, sizeof(line), "play %s|%s|%s %ld %x%s", context.name, device ? device : "-", stream.line,
             buffer ? (long)buffer->target : -1L, (unsigned)flags, volume || together ? " more" : "");
    note(line);
    stream.buffer_frames = buffer && buffer->target != ~0u ? buffer->target / frame_bytes : default_buffer_frames;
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
#ifdef SOUND_SEARCH
    if (stop_playing)
        return 0;
#endif
    return room / asked_frames * asked_frames * frame_bytes;
}

int pa_stream_write(void *s, const void *data, size_t bytes, void (*release)(void *), int64_t offset, int seek)
{
    held_up();
    if (s != &stream || release || offset || seek || bytes % frame_bytes || failing() || lost_now())
        return -1;
    ran_dry("dry");
#ifdef SOUND_SEARCH
    if (reject_write)
        return -1;
    heard(data, bytes / frame_bytes, frame_bytes / 2, 1);
#endif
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
    if (s == &stream && stream.state == pulse_ready)
        finish("free");
    stream.state = stream_none;
}

/* Advances the stream and returns the number of events on this turn.
   Opening the stream counts as one event, whether it succeeds or fails.
   Otherwise each timing or drain callback counts as one. */
static int stream_step(void)
{
    stand_in_told timing = stream.timing, drain = stream.drain;
    if (stream.state == stream_creating) {
        stall("open");
        stream.state = refused("pulse") || still_gone() ? stream_failed : pulse_ready;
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
   piece and counts that as one event. In the search a stalled server
   returns -1 on a wait or after 200 turns without room. */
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
    } else if (stream.state != stream_none)
        did = stream_step();
#ifdef SOUND_SEARCH
    if (stop_playing) {
        /* A live server can still send events without making room.
           End even an unbounded wait so the search can report it. */
        if (wait || ++stream.turns_without_room > 200) {
            sleep_ms(2100);
            return -1;
        }
        sleep_ms(20);
        return 1;
    }
#endif
    if (wait && !did && stream.state == pulse_ready) {
        while (!pa_stream_writable_size(&stream))
            sleep_frames(ahead() + asked_frames - stream.buffer_frames);
        did = 1;
    }
    return did;
}

#ifdef SOUND_SEARCH
int pulse_running(void) { return stream.state != stream_none; }
#endif
