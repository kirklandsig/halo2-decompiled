/* Optional stereo playback through the dynamically loaded PulseAudio simple library. */
#include "output.h"
#include <dlfcn.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* Playback direction and signed little-endian samples in the public PulseAudio ABI. */
enum pulse_direction { pulse_playback = 1 };
enum pulse_format { pulse_s16le = 3 };
struct pulse_spec { enum pulse_format format; uint32_t rate; uint8_t channels; };
struct pa_simple;
struct pa_channel_map;
struct pa_buffer_attr;

static void *library;
static struct pa_simple *connection;
static int (*write_bytes)(struct pa_simple *, const void *, size_t, int *);
static int (*drain)(struct pa_simple *, int *);
static void (*disconnect)(struct pa_simple *);

/* Small driver updates share a ten millisecond host write. */
enum { batch = sound_output_rate / 100 };
static int16_t pending[2 * batch];
static unsigned buffered;
static int failed;

static int pulse_write(const int16_t *stereo, unsigned frames)
{
    while (frames) {
        unsigned take = batch - buffered;
        if (take > frames) take = frames;
        memcpy(pending + 2 * buffered, stereo, take * 2 * sizeof(*stereo));
        buffered += take;
        stereo += 2 * take;
        frames -= take;
        if (buffered == batch) {
            buffered = 0;
            if (write_bytes(connection, pending, sizeof(pending), NULL) < 0) {
                failed = 1;
                return 0;
            }
        }
    }
    return 1;
}

static void pulse_close(void)
{
    if (!failed) {
        if ((buffered && write_bytes(connection, pending, buffered * 2 * sizeof(*pending), NULL) < 0) ||
            drain(connection, NULL) < 0)
            fputs("sound: could not drain host output\n", stderr);
    }
    disconnect(connection);
    connection = NULL;
    dlclose(library);
    library = NULL;
}

const struct sound_sink *sound_host_open(const char *name)
{
    static const struct sound_sink sink = {pulse_write, pulse_close};
    if (strcmp(name, "pulse"))
        return NULL;
    library = dlopen("libpulse-simple.so.0", RTLD_NOW | RTLD_LOCAL);
    if (library) {
        struct pa_simple *(*connect)(const char *, const char *, enum pulse_direction, const char *,
                                     const char *, const struct pulse_spec *, const struct pa_channel_map *,
                                     const struct pa_buffer_attr *, int *) = dlsym(library, "pa_simple_new");
        write_bytes = dlsym(library, "pa_simple_write");
        drain = dlsym(library, "pa_simple_drain");
        disconnect = dlsym(library, "pa_simple_free");
        if (connect && write_bytes && drain && disconnect) {
            const struct pulse_spec format = {pulse_s16le, sound_output_rate, 2};
            connection = connect(NULL, "Halo 2", pulse_playback, NULL, "Game sound", &format, NULL, NULL, NULL);
            if (connection) {
                buffered = 0;
                failed = 0;
                return &sink;
            }
        }
        dlclose(library);
        library = NULL;
    }
    fputs("sound: PulseAudio unavailable, using silence\n", stderr);
    return NULL;
}
