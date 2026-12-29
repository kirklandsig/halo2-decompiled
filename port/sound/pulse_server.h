/* A connection to the sound server of most Linux desktops (PulseAudio, or
   PipeWire in its place) with one stream on it: what the game's sound (pulse.c)
   and the headset (port/online/voice_sound_posix.c) have in common. Both load
   the server's client library when they are asked for sound. Whoever has a
   connection turns the library's main loop, so the library has no thread of its
   own, and each connection belongs to one thread. */
#ifndef PORT_SOUND_PULSE_SERVER_H
#define PORT_SOUND_PULSE_SERVER_H

#include <dlfcn.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "../runtime/monotonic.h"

/* The library of either: the headset needs no package that the game's sound
   does not. */
#define PULSE_LIBRARY "libpulse.so.0"

/* Signed little-endian samples in the library's public interface. */
enum pulse_format { pulse_s16le = 3 };
struct pulse_spec { enum pulse_format format; uint32_t rate; uint8_t channels; };
/* A buffer, in bytes: the most it holds, how full the server keeps it, the
   fill at which playback starts, the least request and a recording's piece.
   All ones leaves a field to the server. */
struct pulse_buffer { uint32_t largest, target, start, request, fragment; };
/* A channel map: how many channels, then each one's position. */
struct pa_channel_map { uint8_t channels; int map[32]; };
/* How far a connection and a stream are; every greater value is an end. */
enum { pulse_connected = 4, pulse_ready = 2 };
/* The target fill counts the device's own buffer too. */
enum { pulse_adjust_latency = 0x2000 };

struct pa_mainloop;
struct pa_mainloop_api;
struct pa_context;
struct pa_stream;

static struct {
    struct pa_mainloop *(*loop_new)(void);
    struct pa_mainloop_api *(*loop_calls)(struct pa_mainloop *);
    int (*loop_turn)(struct pa_mainloop *, int wait, int *result);
    void (*loop_free)(struct pa_mainloop *);
    struct pa_context *(*context_new)(struct pa_mainloop_api *, const char *name);
    int (*context_connect)(struct pa_context *, const char *server, int flags, const void *spawn);
    int (*context_state)(struct pa_context *);
    void (*context_disconnect)(struct pa_context *);
    void (*context_unref)(struct pa_context *);
    struct pa_stream *(*stream_new)(struct pa_context *, const char *name, const struct pulse_spec *,
                                    const struct pa_channel_map *);
    int (*stream_play)(struct pa_stream *, const char *device, const struct pulse_buffer *, int flags,
                       const void *volume, struct pa_stream *together);
    int (*stream_state)(struct pa_stream *);
    size_t (*stream_room)(struct pa_stream *);
    int (*stream_write)(struct pa_stream *, const void *, size_t, void (*release)(void *), int64_t offset, int seek);
    void (*stream_unref)(struct pa_stream *);
} pulse;

/* A call of the library: the pointer it goes to, and its name. */
struct pulse_call { void *call; const char *name; };

/* Looks up the COUNT calls in WANTED and stores each address in its
   function pointer. Returns 1 if all calls are present. At the first
   missing call it returns 0 and leaves the earlier addresses in place. */
static inline int pulse_look_up(void *library, const struct pulse_call *wanted, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        void *found = dlsym(library, wanted[i].name);
        if (!found)
            return 0;
        memcpy(wanted[i].call, &found, sizeof(found)); /* C converts no object's pointer to a function's */
    }
    return 1;
}

static inline int pulse_look_up_common(void *library)
{
    static const struct pulse_call common[] = {
        {&pulse.loop_new, "pa_mainloop_new"}, {&pulse.loop_calls, "pa_mainloop_get_api"},
        {&pulse.loop_turn, "pa_mainloop_iterate"}, {&pulse.loop_free, "pa_mainloop_free"},
        {&pulse.context_new, "pa_context_new"}, {&pulse.context_connect, "pa_context_connect"},
        {&pulse.context_state, "pa_context_get_state"}, {&pulse.context_disconnect, "pa_context_disconnect"},
        {&pulse.context_unref, "pa_context_unref"}, {&pulse.stream_new, "pa_stream_new"},
        {&pulse.stream_play, "pa_stream_connect_playback"}, {&pulse.stream_state, "pa_stream_get_state"},
        {&pulse.stream_room, "pa_stream_writable_size"}, {&pulse.stream_write, "pa_stream_write"},
        {&pulse.stream_unref, "pa_stream_unref"},
    };
    return pulse_look_up(library, common, sizeof(common) / sizeof(common[0]));
}

/* Each pointer is NULL until its object exists. A failed connection
   attempt can leave the loop and context here until pulse_leave
   releases them and clears all three pointers. */
struct pulse_server {
    struct pa_mainloop *loop;
    struct pa_context *connection;
    struct pa_stream *stream;
    int patience_ms; /* how long a wait goes on while the server says nothing (pulse_wait); 0: without an end */
};

/* Runs the library's main loop once to send pending data and call the
   callbacks for server events. Returns the number of events handled,
   zero if there is no work, or a negative value if the loop fails or
   the connection or stream ends. With WAIT set, the loop waits for work. */
static inline int pulse_turn(struct pulse_server *server, int wait)
{
    int did = pulse.loop_turn(server->loop, wait, NULL);
    if (pulse.context_state(server->connection) > pulse_connected ||
        (server->stream && pulse.stream_state(server->stream) > pulse_ready))
        return -1;
    return did;
}

/* Waits until the server gives the loop something to do, and turns the loop.
   Returns a negative value when the connection or stream is over, or when the
   server has said nothing for patience_ms. Otherwise returns what pulse_turn
   gives. Each look at the loop counts for at most 50 ms of the patience, however
   long it lasted, so a PC that sleeps does not use it up. */
static inline int pulse_wait(struct pulse_server *server)
{
    enum { pause_ms = 2, look_us = 50000 };
    const struct timespec pause = {0, pause_ms * 1000000};
    uint64_t waited_us = 0, before = port_monotonic_us();
    int did;
    if (!server->patience_ms)
        return pulse_turn(server, 1);
    while (!(did = pulse_turn(server, 0)) && waited_us < server->patience_ms * 1000ull) {
        nanosleep(&pause, NULL);
        waited_us += port_monotonic_spent_us(&before, look_us);
    }
    return did ? did : -1;
}

/* Starts a connection to the user's server. Returns 1 if the attempt
   starts and 0 if it fails at once. In either case the caller must
   call pulse_leave when it finishes with the server. */
static inline int pulse_seek(struct pulse_server *server, int flags)
{
    server->loop = pulse.loop_new();
    server->connection = server->loop ? pulse.context_new(pulse.loop_calls(server->loop), "Halo 2") : NULL;
    return server->connection && pulse.context_connect(server->connection, NULL, flags, NULL) >= 0;
}

/* Connects, and waits until the server has answered. Returns 1 with a connection.
   Returns 0 without one, or when the server says nothing for patience_ms
   (pulse_wait). */
static inline int pulse_reach(struct pulse_server *server)
{
    int going = pulse_seek(server, 0);
    while (going && pulse.context_state(server->connection) != pulse_connected)
        going = pulse_wait(server) >= 0;
    return going;
}

/* Waits until a stream that was asked for can play or record, and returns 1.
   Returns 0 when the server refuses it, or says nothing for patience_ms
   (pulse_wait). */
static inline int pulse_await_stream(struct pulse_server *server)
{
    while (pulse.stream_state(server->stream) != pulse_ready)
        if (pulse_wait(server) < 0)
            return 0;
    return 1;
}

/* Hands samples to the library as the server makes room for them.
   Returns 1 when the library accepts all BYTES. Returns 0 if a write or
   the main loop fails, if the connection or stream ends, or if there is no
   room and the server says nothing for patience_ms (pulse_wait).
   The next turns of the loop send the last samples (pulse_send). */
static inline int pulse_write(struct pulse_server *server, const void *samples, size_t bytes)
{
    const char *next = samples;
    while (bytes) {
        size_t room = pulse.stream_room(server->stream), part = room < bytes ? room : bytes;
        if (!part) {
            if (pulse_wait(server) < 0)
                return 0;
            continue;
        }
        if (pulse.stream_write(server->stream, next, part, NULL, 0, 0) < 0)
            return 0;
        next += part;
        bytes -= part;
    }
    return 1;
}

/* Runs the loop without waiting until it has no more work.
   Returns 1 when the loop is idle and 0 if the loop fails or
   the connection or stream ends. */
static inline int pulse_send(struct pulse_server *server)
{
    int did;
    while ((did = pulse_turn(server, 0)) > 0)
        ;
    return did == 0;
}

static inline void pulse_leave(struct pulse_server *server)
{
    if (server->stream)
        pulse.stream_unref(server->stream);
    if (server->connection) {
        pulse.context_disconnect(server->connection);
        pulse.context_unref(server->connection);
    }
    if (server->loop)
        pulse.loop_free(server->loop);
    server->loop = NULL;
    server->connection = NULL;
    server->stream = NULL;
}

#endif
