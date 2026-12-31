/* Stands in for the ALSA library in test.py's output tests. Implements the
   calls that alsa.c makes on a device described by outputs_test_host.h's
   settings. */
#include "outputs_test_host.h"
#ifdef SOUND_SEARCH
extern int reject_write, stop_playing;
void heard(const int16_t *, unsigned, unsigned, int);
#endif

struct stand_in_stream { int dry; }; /* dry: it refuses writes until it is recovered */
static struct stand_in_stream stream;
static unsigned long buffer_frames;
static unsigned opened_channels;
#ifdef SOUND_SEARCH
static int live;
int alsa_running(void) { return live; }
#endif

/* The device the speaker question opens (with the flag that turns the
   library's channel conversion off), and what it answers: the fewest and
   most channels, and the maps it offers (each a count and positions). */
enum { own_channels = 0x20000, fixed_channel_map = 1, max_offered_maps = 4 };
static struct stand_in_stream query_device;
struct stand_in_shape { unsigned fewest, most; };
struct stand_in_map { unsigned channels; unsigned position[max_speaker_positions]; };
struct stand_in_offered { int kind; struct stand_in_map map; };
static struct stand_in_map offered_maps[max_offered_maps];
static unsigned offered_count;

/* Reads the device's channel limits and speaker maps from SOUND_STAND_IN_SPEAKERS
   ("FEWEST-MOST/MAP/MAP..."). Defaults to a stereo device. */
static void device_setting(struct stand_in_shape *shape)
{
    const char *setting = speakers_setting();
    shape->fewest = shape->most = 2;
    offered_count = 0;
    if (!setting)
        return;
    char *end;
    shape->fewest = (unsigned)strtoul(setting, &end, 10);
    shape->most = *end == '-' ? (unsigned)strtoul(end + 1, &end, 10) : shape->fewest;
    while (*end == '/' && offered_count < max_offered_maps) {
        struct stand_in_map *map = &offered_maps[offered_count++];
        map->channels = numbers(end + 1, map->position);
        end = strchr(end + 1, '/');
        if (!end)
            break;
    }
}

int snd_pcm_open(struct stand_in_stream **out, const char *name, int direction, int mode)
{
    char line[256];
    snprintf(line, sizeof(line), "open %s %d %d", name, direction, mode);
    if (mode & own_channels) {
        const char *setting = speakers_setting();
        log_speaker_step(line);
        stall("ask");
        if (refused("alsa") || (setting && !strcmp(setting, "fail")))
            return -EBUSY;
        *out = &query_device;
        return 0;
    }
    setup();
    note(line);
    stall("open");
    if (refused("alsa") || (still_gone() && !lose_shape)) {
        finish("refused");
        return gone ? -ENODEV : -EBUSY;
    }
    stream.dry = 0;
#ifdef SOUND_SEARCH
    live++;
#endif
    *out = &stream;
    return 0;
}

int snd_pcm_nonblock(struct stand_in_stream *s, int no_wait)
{
    char line[32];
    (void)s;
    snprintf(line, sizeof(line), "wait %d", no_wait);
    note(line);
    return 0;
}

int snd_pcm_set_params(struct stand_in_stream *s, int format, int access, unsigned channels, unsigned hz,
                       int resample, unsigned latency)
{
    char line[96];
    (void)s;
    snprintf(line, sizeof(line), "shape %d %d %u %u %d %u", format, access, channels, hz, resample, latency);
    note(line);
    if (refused("six") && channels > 2)
        return -EINVAL;
    frame_bytes = 2 * (channels ? channels : 2);
    opened_channels = channels;
    buffer_frames = latency / 1000 * (rate / 1000);
    return still_gone() ? -ENODEV : 0;
}

int snd_pcm_hw_params_malloc(struct stand_in_shape **shape)
{
    log_speaker_step("shape new");
    *shape = calloc(1, sizeof(**shape));
    return *shape ? 0 : -ENOMEM;
}

void snd_pcm_hw_params_free(struct stand_in_shape *shape)
{
    log_speaker_step("shape free");
    free(shape);
}

int snd_pcm_hw_params_any(struct stand_in_stream *s, struct stand_in_shape *shape)
{
    char line[64];
    if (s != &query_device)
        return -EINVAL;
    device_setting(shape);
    snprintf(line, sizeof(line), "channels %u-%u, %u maps", shape->fewest, shape->most, offered_count);
    log_speaker_step(line);
    return 0;
}

int snd_pcm_hw_params_get_channels_min(const struct stand_in_shape *shape, unsigned *value)
{
    *value = shape->fewest;
    return 0;
}

int snd_pcm_hw_params_get_channels_max(const struct stand_in_shape *shape, unsigned *value)
{
    *value = shape->most;
    return 0;
}

/* The maps offered, NULL when none (as a device without maps answers). */
struct stand_in_offered **snd_pcm_query_chmaps(struct stand_in_stream *s)
{
    char line[32];
    snprintf(line, sizeof(line), "maps %u", s == &query_device ? offered_count : 0);
    log_speaker_step(line);
    if (s != &query_device || !offered_count)
        return NULL;
    struct stand_in_offered **maps = calloc(offered_count + 1, sizeof(*maps));
    for (unsigned i = 0; maps && i < offered_count; ++i) {
        maps[i] = malloc(sizeof(**maps));
        if (maps[i]) {
            maps[i]->kind = fixed_channel_map;
            maps[i]->map = offered_maps[i];
        }
    }
    return maps;
}

void snd_pcm_free_chmaps(struct stand_in_offered **maps)
{
    log_speaker_step("maps free");
    for (unsigned i = 0; maps && maps[i]; ++i)
        free(maps[i]);
    free(maps);
}

/* Returns a copy of the first offered map with the playback device's
   channel count, or NULL if none matches or allocation fails.
   Records the matching map in the device's list of calls. */
struct stand_in_map *snd_pcm_get_chmap(struct stand_in_stream *s)
{
    struct stand_in_shape shape;
    char line[64];
    if (s != &stream || !speakers_setting())
        return NULL;
    device_setting(&shape);
    for (unsigned i = 0; i < offered_count; ++i)
        if (offered_maps[i].channels == opened_channels) {
            struct stand_in_map *map = malloc(sizeof(*map));
            if (map)
                *map = offered_maps[i];
            int at = snprintf(line, sizeof(line), "map");
            for (unsigned c = 0; c < offered_maps[i].channels && at > 0 && at < (int)sizeof(line); ++c)
                at += snprintf(line + at, sizeof(line) - (size_t)at, "%c%u", c ? ',' : ' ', offered_maps[i].position[c]);
            note(line);
            return map;
        }
    return NULL;
}

long snd_pcm_writei(struct stand_in_stream *s, const void *data, unsigned long frames)
{
    held_up();
    if (s->dry)
        return -EPIPE;
    if (failing())
        return -EIO;
    if (lost_now())
        return -ENODEV;
    if (ran_dry("underrun")) {
        s->dry = 1;
        return -EPIPE;
    }
#ifdef SOUND_SEARCH
    if (reject_write)
        return -ENODEV;
    if (stop_playing)
        return 0;
    heard(data, frames, opened_channels, 0);
#endif
    take(data, (unsigned)frames, buffer_frames);
    return (long)frames;
}

/* Stores in FRAMES how many frames are still to be heard and returns 0.
   These are the frames not played yet, plus the headset delay. The call
   stays out of the log because it comes after each successful write. */
int snd_pcm_delay(struct stand_in_stream *s, long *frames)
{
    (void)s;
    *frames = (long)(ahead() + headset_ms() * (rate / 1000));
    return 0;
}

int snd_pcm_recover(struct stand_in_stream *s, int error, int silent)
{
    char line[48];
    snprintf(line, sizeof(line), "recover %d %d", error, silent);
    note(line);
    if (error != -EPIPE)
        return error;
    s->dry = 0;
    started = 0;
    return 0;
}

int snd_pcm_drain(struct stand_in_stream *s)
{
    (void)s;
    stall("drain");
    drained();
    note("drain");
    return 0;
}

int snd_pcm_close(struct stand_in_stream *s)
{
    if (s == &query_device) {
        log_speaker_step("close");
        return 0;
    }
#ifdef SOUND_SEARCH
    live--;
#endif
    finish("close");
    return 0;
}

/* Accepts the error handler without installing it and returns 0.
   The call stays out of the log because the log belongs to the device.
   The library gets this call before the device opens and after it closes. */
int snd_lib_error_set_handler(void *handler)
{
    (void)handler;
    return 0;
}
