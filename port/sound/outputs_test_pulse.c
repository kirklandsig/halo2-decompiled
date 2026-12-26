/* The calls of the sound server's library that pulse.c makes, with a server and
   a device that outputs_test_host.h's settings describe. */
#include "outputs_test_host.h"

struct stand_in_spec { int format; uint32_t rate; uint8_t channels; };
struct stand_in_buffer { uint32_t largest, target, start, request, fragment; };
struct stand_in_connection { int open; };
static struct stand_in_connection connection;
static unsigned long buffer_frames;

/* The server's public channel map: a count, then each channel's position. */
struct stand_in_map { uint8_t channels; int map[32]; };

struct stand_in_connection *pa_simple_new(const char *server, const char *name, int direction, const char *device,
                                          const char *stream, const struct stand_in_spec *spec,
                                          const struct stand_in_map *map, const struct stand_in_buffer *buffer,
                                          int *error)
{
    char line[256], positions[96] = "-";
    setup();
    if (map) {
        int at = snprintf(positions, sizeof(positions), "map%u", (unsigned)map->channels);
        for (unsigned i = 0; i < map->channels && i < 8 && at > 0 && at < (int)sizeof(positions); ++i)
            at += snprintf(positions + at, sizeof(positions) - (size_t)at, "%c%d", i ? ',' : ':', map->map[i]);
    }
    snprintf(line, sizeof(line), "connect %s|%s|%s|%s %d %d %u %u %s %ld", server ? server : "-", name,
             device ? device : "-", stream, direction, spec->format, spec->rate, spec->channels, positions,
             buffer ? (long)buffer->target : -1L);
    note(line);
    frame_bytes = 2 * (spec->channels ? spec->channels : 2);
    if (error)
        *error = 0;
    stall("open");
    if (refused("pulse") || still_gone()) {
        finish("refused");
        return NULL;
    }
    buffer_frames = buffer && buffer->target != ~0u ? buffer->target / frame_bytes : 2 * rate;
    connection.open = 1;
    return &connection;
}

int pa_simple_write(struct stand_in_connection *c, const void *data, size_t bytes, int *error)
{
    (void)c;
    (void)error;
    held_up();
    if (failing() || lost_now())
        return -1;
    ran_dry("dry");
    take(data, (unsigned)(bytes / frame_bytes), buffer_frames);
    return 0;
}

/* The time until the last frame taken plays, in microseconds (not listed:
   it is asked at every write). */
uint64_t pa_simple_get_latency(struct stand_in_connection *c, int *error)
{
    uint64_t now = port_monotonic_us();
    (void)c;
    if (error)
        *error = 0;
    return play_end > now ? play_end - now : 0;
}

int pa_simple_drain(struct stand_in_connection *c, int *error)
{
    (void)c;
    (void)error;
    stall("drain");
    drained();
    note("drain");
    return 0;
}

void pa_simple_free(struct stand_in_connection *c)
{
    c->open = 0;
    finish("free");
}

/* The calls that the question for the speakers makes: a loop that it turns, a
   connection that comes as the loop turns (or fails for "fail" and a refused
   server, or never comes for "never"), and the description of the default
   device, the "sink", on the turn after it was asked for, with the end of the
   list behind it. The sink's record has the first fields of the library's. */
enum { context_connecting = 1, context_ready = 4, context_failed = 5 };
struct stand_in_sink {
    const char *name;
    uint32_t index;
    const char *description;
    struct stand_in_spec spec;
    struct stand_in_map map;
};
typedef void (*stand_in_described)(void *context, const struct stand_in_sink *sink, int last, void *data);
static int loop_token, calls_token, operation_token;
static struct { int state; stand_in_described answer; void *data; } context;

void *pa_mainloop_new(void)
{
    asked("loop new");
    stall("ask");
    memset(&context, 0, sizeof(context));
    return &loop_token;
}

void *pa_mainloop_get_api(void *loop)
{
    return loop == &loop_token ? &calls_token : NULL;
}

void *pa_context_new(void *calls, const char *name)
{
    char line[96];
    snprintf(line, sizeof(line), "context %s", name);
    asked(line);
    return calls == &calls_token ? &context : NULL;
}

int pa_context_connect(void *c, const char *server, int flags, const void *spawn)
{
    char line[96];
    (void)c;
    snprintf(line, sizeof(line), "connect %s %d %s", server ? server : "-", flags, spawn ? "spawn" : "-");
    asked(line);
    context.state = context_connecting;
    return 0;
}

int pa_context_get_state(void *c)
{
    (void)c;
    return context.state;
}

void *pa_context_get_sink_info_by_name(void *c, const char *name, stand_in_described answer, void *data)
{
    char line[96];
    (void)c;
    snprintf(line, sizeof(line), "sink %s", name);
    asked(line);
    context.answer = answer;
    context.data = data;
    return &operation_token;
}

/* One turn: the connection moves on, or the sink asked for is described. */
int pa_mainloop_iterate(void *loop, int block, int *result)
{
    const char *setting = speakers_setting();
    (void)loop;
    (void)block;
    if (result)
        *result = 0;
    if (context.state == context_connecting) {
        if (setting && !strcmp(setting, "never"))
            return 0;
        context.state = refused("pulse") || (setting && !strcmp(setting, "fail")) ? context_failed : context_ready;
        return 1;
    }
    if (context.answer) {
        struct stand_in_sink sink;
        unsigned positions[8];
        memset(&sink, 0, sizeof(sink));
        sink.name = "stand-in";
        sink.description = "stand-in sink";
        sink.spec.format = 3;
        sink.spec.rate = rate;
        if (setting) {
            sink.map.channels = (uint8_t)numbers(setting, positions);
            for (unsigned i = 0; i < sink.map.channels; ++i)
                sink.map.map[i] = (int)positions[i];
        } else {
            sink.map.channels = 2;
            sink.map.map[0] = 1;
            sink.map.map[1] = 2;
        }
        sink.spec.channels = sink.map.channels;
        stand_in_described answer = context.answer;
        context.answer = NULL;
        answer(&context, &sink, 0, context.data);
        answer(&context, NULL, 1, context.data);
        return 2;
    }
    return 0;
}

void pa_operation_unref(void *operation)
{
    asked(operation == &operation_token ? "operation unref" : "operation unref (not ours)");
}

void pa_context_disconnect(void *c)
{
    (void)c;
    asked("disconnect");
}

void pa_context_unref(void *c)
{
    (void)c;
    asked("context unref");
}

void pa_mainloop_free(void *loop)
{
    asked(loop == &loop_token ? "loop free" : "loop free (not ours)");
}
