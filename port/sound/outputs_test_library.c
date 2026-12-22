/* Stand-ins for the host sound libraries, for test.py's host outputs part,
   so no test needs a sound card or a sound server. One source, built three
   ways: STAND_IN_ALSA gives the kernel sound library's calls alsa.c makes,
   STAND_IN_PULSE the sound server's calls pulse.c makes (both as Linux
   shared libraries), STAND_IN_WAVE the wave calls and the component
   library's calls output_windows.c makes (a Windows DLL; test.py exports
   them under the system's names).
   Each plays at the pace of a real device on the host's clock (slower with
   SOUND_STAND_IN_SLOW=N; SOUND_STAND_IN_PPM=N plays N parts in a million
   fast, or slow when N is below 0, as a device whose own clock is off the
   host's), tells how much it holds not played yet (the kernel library's
   delay, the server's latency), writes every frame it takes, as raw stereo
   16-bit words (six words a frame for a six-channel device), to the file
   SOUND_STAND_IN_RECORD and its calls, one a
   line, to that name with ".calls" added (with SOUND_STAND_IN_APPEND=1
   each device opened adds to both, so in a process that opens it more
   than once each device's frames follow the last one's, and its close
   line gives how many it took: a library unloaded at each close keeps
   nothing of its own between devices); a write that comes after the
   device has played everything it took is listed too ("underrun" from the
   kernel library's, "dry" from the others, with how long the device had
   been dry in microseconds, the frames it took before, how long since the
   output's write before it, and the most the device held in hand after
   any of the output's last ten writes, both in microseconds: so a dry
   spell shows whether the output had its reserve with the device and was
   then held up longer than that, or kept too little). SOUND_STAND_IN_REFUSE=alsa,
   pulse or wave refuses the device; SOUND_STAND_IN_FAIL_AFTER=N fails
   every write after the first N ("all": every write); SOUND_STAND_IN_HOLD=N:MS holds the
   write after the first N up for MS milliseconds before the device looks
   at it (the output's thread held up, as a busy machine does now and then,
   at a known moment); SOUND_STAND_IN_STALL=WHAT:MS has one of the
   libraries' calls take that much longer, as when a server does not answer:
   the device's opening (open), and from the Linux libraries the question
   about the speakers (ask) or the last sound's wait (drain); more than one
   with commas between. A device that waits for room sleeps once until its
   buffer has it, as a real device's write sleeps in the kernel, rather than
   looking every millisecond (a minute of steady stream then costs the output's
   thread about 100 wakes a second, not 750). The wave device's own thread,
   like a system library's, stays after the device is closed: it is started
   with the first device and runs this library's code until the process
   ends, waking when a block is due and at least every 10 ms.

   The wave device can also do what a real one does when it is pulled out
   (SOUND_STAND_IN_LOSE=N:MS:HOW): after N writes to the first device it is
   gone, no device opens for MS milliseconds (the answer for no such
   device), and then one does. HOW is "write" (the next write is refused as
   a device with no driver is, and a reset gives the blocks back), "stuck"
   (writes are taken but nothing plays any more; the reset, the unprepare
   and the close all fail and the blocks stay with the device, which fills
   their samples with a pattern and marks them done later, while the next
   device plays: a program that had freed them or used them again shows it)
   or "absent" (no device from the start, N not used). "taken"
   (SOUND_STAND_IN_LOSE=0:MS:taken) is "absent" with the answer for a device
   another program has, and "halfway" opens and then refuses to be held
   still until MS has gone by. The kernel library's and the server's stand-ins
   know "write" (the next write fails for good, as on a card pulled out or a
   server that ended, and nothing opens for MS milliseconds), and the kernel
   library's "shape", whose device opens again at once but refuses its format
   until MS has gone by. These two outputs let their library go with the
   device, and this file's memory with it, so the time until which there is
   none is kept in SOUND_STAND_IN_LOST, a setting of 20 digits that is
   written in its place. SOUND_STAND_IN_REFUSE=six refuses only a format of
   more than two channels, as a device that has no more does.

   Each stand-in also answers the outputs' question about the host's
   speakers (the server's default sink, the kernel library device's
   channels and channel maps, and on Windows the component library's calls
   and the three objects of the system's speaker setup) from
   SOUND_STAND_IN_SPEAKERS: for the server the sink's channel map in its
   numbering ("1,2,3,7,5,6"), "fail" for a server that refuses the
   connection, "never" for one that never answers; for the kernel library
   the device's fewest and most channels, then each channel map it offers
   ("2-8/3,4/3,4,5,6,7,8"; the playback device's own map is the offered one
   of its channels), or "fail"; for Windows the mix format's channels and
   speaker mask in hexadecimal ("6:3f"), "none" for no default device, or
   "fail". Unset, each answers as a stereo host and lists nothing. Set,
   each step of the question is listed, one a line, in the file
   SOUND_STAND_IN_RECORD names with ".speakers" added (opened for each line
   and added to, so a library unloaded between the question and the device
   loses nothing). */
#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { rate = 48000 };
/* A frame's bytes, from the device's open: the stereo pair's 4 unless it
   asks for six channels. */
static unsigned frame_bytes = 4;

static FILE *frames_file, *calls_file;
static unsigned slow;
/* SOUND_STAND_IN_PPM, and the part of a microsecond carried from one
   write's time to the next. (Each write's time once dropped its part of a
   microsecond when no drift was asked for, which made the device fast by
   up to a microsecond a write: through the wave output's short blocks
   15 to 20 parts in a million, so that a long run's following repeated
   frames for a drift the device did not have.) */
static long ppm;
static double carry_us;
/* The frames given a time to play and those times added up, listed at the
   close ("pace", frames and microseconds) so a test can see the pace kept
   to the microsecond. */
static unsigned long paced_frames;
static double paced_us;
static unsigned long fail_after, writes, taken;
static int fail_all;
static uint64_t play_end; /* when everything taken will have played, in microseconds */
static int started;
/* A paused device (the wave calls') plays nothing and keeps its place:
   what it takes then plays from the restart on. */
static int paused;
static uint64_t paused_at;
/* When the output's previous write came (0: none yet), and what the device
   held in hand after each of its last writes, in microseconds. */
static uint64_t last_write;
enum { in_hand_writes = 10 };
static unsigned long in_hand[in_hand_writes];
static unsigned in_hand_next;
/* SOUND_STAND_IN_HOLD: the write after hold_after is held hold_ms. */
static unsigned long hold_after, hold_ms, writes_seen;

/* Microseconds on the monotonic clock; the sums below stay 32 bits wide
   where they divide, so the Windows build needs no division helper. */
static uint64_t now_us(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000000u + (unsigned long)(now.tv_nsec / 1000);
}

/* One sleep for as long as a number of frames plays at the device's pace
   (under Wine a run of short sleeps lasts far longer than their sum). */
static void sleep_frames(unsigned long frames)
{
    unsigned long us = ppm ? (unsigned long)(frames * 1e6 * slow / (rate * (1 + ppm * 1e-6)))
                           : frames * 1000 / (rate / 1000) * slow;
    const struct timespec pause = {(time_t)(us / 1000000), (long)(us % 1000000) * 1000 + 1000};
    nanosleep(&pause, NULL);
}

static void note(const char *text)
{
    if (calls_file) {
        fwrite(text, 1, strlen(text), calls_file);
        fwrite("\n", 1, 1, calls_file);
        fflush(calls_file);
    }
}

static void setup(void)
{
    const char *record = getenv("SOUND_STAND_IN_RECORD");
    frame_bytes = 4;
    const char *factor = getenv("SOUND_STAND_IN_SLOW");
    const char *fail = getenv("SOUND_STAND_IN_FAIL_AFTER");
    const char *hold = getenv("SOUND_STAND_IN_HOLD");
    const char *pace = getenv("SOUND_STAND_IN_PPM");
    const char *append = getenv("SOUND_STAND_IN_APPEND");
    if (record && *record && !frames_file) {
        char name[1024];
        int adding = append && !strcmp(append, "1");
        frames_file = fopen(record, adding ? "ab" : "wb");
        snprintf(name, sizeof(name), "%s.calls", record);
        calls_file = fopen(name, adding ? "a" : "w");
    }
    slow = factor && atoi(factor) > 0 ? (unsigned)atoi(factor) : 1;
    ppm = pace ? strtol(pace, NULL, 10) : 0;
    if (ppm <= -100000 || ppm >= 100000)
        ppm = 0;
    carry_us = 0;
    paced_frames = 0;
    paced_us = 0;
    fail_after = fail ? strtoul(fail, NULL, 10) : 0;
    fail_all = fail && !strcmp(fail, "all");
    writes = taken = 0;
    play_end = 0;
    started = 0;
    last_write = 0;
    memset(in_hand, 0, sizeof(in_hand));
    in_hand_next = 0;
    hold_after = hold_ms = writes_seen = 0;
    if (hold && *hold) {
        char *end;
        hold_after = strtoul(hold, &end, 10);
        hold_ms = *end == ':' ? strtoul(end + 1, NULL, 10) : 0;
    }
}

/* SOUND_STAND_IN_HOLD's one held write (on the output's thread). */
static void held_up(void)
{
    if (hold_ms && ++writes_seen == hold_after + 1) {
        char line[64];
        snprintf(line, sizeof(line), "hold %lu %lu", hold_ms, taken);
        note(line);
        /* one sleep: under Wine a millisecond's sleep lasts up to a few */
        const struct timespec pause = {(time_t)(hold_ms / 1000), (long)(hold_ms % 1000) * 1000000};
        nanosleep(&pause, NULL);
    }
}

/* SOUND_STAND_IN_STALL: each call named there takes its time. */
static void stall(const char *what)
{
    size_t length = strlen(what);
    for (const char *at = getenv("SOUND_STAND_IN_STALL"); at; at = strchr(at, ',')) {
        at += *at == ',';
        if (!strncmp(at, what, length) && at[length] == ':') {
            unsigned long ms = strtoul(at + length + 1, NULL, 10);
            const struct timespec pause = {(time_t)(ms / 1000), (long)(ms % 1000) * 1000000};
            nanosleep(&pause, NULL);
        }
    }
}

static int refused(const char *kind)
{
    const char *refuse = getenv("SOUND_STAND_IN_REFUSE");
    return refuse && !strcmp(refuse, kind);
}

/* SOUND_STAND_IN_SPEAKERS, or NULL when unset. */
static const char *speakers_setting(void)
{
    const char *setting = getenv("SOUND_STAND_IN_SPEAKERS");
    return setting && *setting ? setting : NULL;
}

/* One step of the speaker question, listed when the setting is given. */
static void asked(const char *text)
{
    const char *record = getenv("SOUND_STAND_IN_RECORD");
    char name[1024];
    if (!speakers_setting() || !record || !*record)
        return;
    snprintf(name, sizeof(name), "%s.speakers", record);
    FILE *file = fopen(name, "a");
    if (file) {
        fprintf(file, "%s\n", text);
        fclose(file);
    }
}

#ifndef STAND_IN_WAVE
/* A comma list of up to 8 numbers; how many were read. */
static unsigned numbers(const char *text, unsigned *out)
{
    unsigned count = 0;
    while (text && *text && count < 8) {
        char *end;
        out[count++] = (unsigned)strtoul(text, &end, 10);
        if (end == text)
            return count - 1;
        text = *end == ',' ? end + 1 : NULL;
    }
    return count;
}
#endif

static int failing(void)
{
    return fail_all || (fail_after && ++writes > fail_after);
}

static void finish(const char *what)
{
    char line[96];
    if (paced_frames) {
        snprintf(line, sizeof(line), "pace %lu %.0f", paced_frames, paced_us);
        note(line);
    }
    snprintf(line, sizeof(line), "%s %lu", what, taken);
    note(line);
    if (frames_file)
        fclose(frames_file);
    if (calls_file)
        fclose(calls_file);
    frames_file = calls_file = NULL;
}

/* SOUND_STAND_IN_LOSE (above): what is lost and how, whether it has been,
   until when no device opens. */
enum { lose_none, lose_write, lose_stuck, lose_absent };
static int lose_how, lose_read, lose_taken, lose_halfway, lose_shape, gone, stuck;
static unsigned long lose_after, lose_ms, lose_writes;
static uint64_t gone_until;

static char *lost_place(void)
{
    char *place = getenv("SOUND_STAND_IN_LOST");
    return place && strlen(place) == 20 ? place : NULL;
}

/* until when the device is lost, as an earlier load of this library kept it;
   0 for none (the Windows build's headers have no call for 64 bits) */
static uint64_t lost_before(void)
{
    const char *place = lost_place();
    uint64_t time = 0;
    while (place && *place >= '0' && *place <= '9')
        time = time * 10 + (uint64_t)(*place++ - '0');
    return time;
}

static void lose_setting(void)
{
    const char *setting = getenv("SOUND_STAND_IN_LOSE");
    char *end;
    if (lose_read)
        return;
    lose_read = 1;
    if (!setting || !*setting)
        return;
    lose_after = strtoul(setting, &end, 10);
    lose_ms = *end == ':' ? strtoul(end + 1, &end, 10) : 0;
    if (*end != ':')
        return;
    lose_taken = !strcmp(end + 1, "taken");
    lose_halfway = !strcmp(end + 1, "halfway");
    lose_shape = !strcmp(end + 1, "shape");
    lose_how = !strcmp(end + 1, "write") || lose_shape ? lose_write : !strcmp(end + 1, "stuck") ? lose_stuck : lose_absent;
    if (lose_how == lose_absent) {
        gone = 1;
        gone_until = lost_before() ? lost_before() : now_us() + (uint64_t)lose_ms * 1000;
        if (lost_place()) /* (the Linux libraries are loaded again at each look) */
            snprintf(lost_place(), 21, "%020llu", (unsigned long long)gone_until);
    } else if (lost_before()) {
        gone = 1; /* lost before this library was loaded again */
        gone_until = lost_before();
    }
}

/* One write to the device; 1 when it is gone by now. */
static int lost_now(void)
{
    if (!gone && (lose_how == lose_write || lose_how == lose_stuck) && !gone_until && lose_writes++ >= lose_after) {
        char line[64];
        gone = 1;
        stuck = lose_how == lose_stuck;
        gone_until = now_us() + (uint64_t)lose_ms * 1000;
        if (lost_place())
            snprintf(lost_place(), 21, "%020llu", (unsigned long long)gone_until);
        snprintf(line, sizeof(line), "gone %lu", taken);
        note(line);
    }
    return gone;
}

/* 1 while no device is there to open (a lost one's time has not passed). */
static int still_gone(void)
{
    lose_setting();
    if (gone && now_us() >= gone_until)
        gone = stuck = 0;
    return gone;
}

/* The frames the device holds that have not played yet. */
static unsigned long ahead(void)
{
    uint64_t now = now_us();
    unsigned long left = play_end > now + 60000000u ? 60000000u : play_end > now ? (unsigned long)(play_end - now) : 0;
    if (ppm)
        return (unsigned long)(left * (rate * (1 + ppm * 1e-6)) / 1e6 / slow);
    return left / slow * (rate / 1000) / 1000;
}

/* How long a number of frames plays, in microseconds. */
static unsigned long play_us(unsigned long frames)
{
    double us = frames * 1e6 * slow / (rate * (1 + ppm * 1e-6)) + carry_us;
    unsigned long whole = (unsigned long)us;
    carry_us = us - whole;
    paced_frames += frames;
    paced_us += whole;
    return whole;
}

/* A device that was given frames and has played them all has run dry:
   listed as what, how long ago (us) and after how many frames. */
static int ran_dry(const char *what)
{
    uint64_t now = now_us();
    if (!started || paused || now <= play_end)
        return 0;
    char line[128];
    uint64_t dry = now - play_end, gap = last_write ? now - last_write : 0;
    unsigned long most = 0;
    for (unsigned i = 0; i < in_hand_writes; ++i)
        most = in_hand[i] > most ? in_hand[i] : most;
    snprintf(line, sizeof(line), "%s %lu %lu %lu %lu", what, dry > 4000000000u ? 4000000000ul : (unsigned long)dry,
             taken, gap > 4000000000u ? 4000000000ul : (unsigned long)gap, most);
    note(line);
    return 1;
}

/* Frames play after the ones already taken; a device that waits for room
   takes them when they fit in its buffer (or it is empty), sleeping until
   then. */
static void take(const void *data, unsigned frames, unsigned long room)
{
    unsigned long unplayed;
    while (room && (unplayed = ahead()) != 0 && unplayed + frames > room)
        sleep_frames(unplayed + frames - room);
    uint64_t now = paused ? paused_at : now_us();
    play_end = (play_end > now ? play_end : now) + play_us(frames);
    started = 1;
    taken += frames;
    /* a paused device holds all it took; a playing one what is still to play */
    uint64_t held_us = play_end - now;
    in_hand[in_hand_next] = held_us > 4000000000u ? 4000000000ul : (unsigned long)held_us;
    in_hand_next = (in_hand_next + 1) % in_hand_writes;
    last_write = paused ? now_us() : now;
    if (frames_file && data)
        fwrite(data, frame_bytes, frames, frames_file);
}

#ifndef STAND_IN_WAVE
static void drained(void)
{
    unsigned long unplayed;
    while ((unplayed = ahead()) != 0)
        sleep_frames(unplayed);
}
#endif

#if defined(STAND_IN_ALSA)

struct stand_in_stream { int dry; };
static struct stand_in_stream stream;
static unsigned long buffer_frames;
static unsigned opened_channels;

/* The device the speaker question opens (with the flag that turns the
   library's channel conversion off), and what it answers: the fewest and
   most channels, and the maps it offers (each a count and positions). */
enum { own_channels = 0x20000 };
static struct stand_in_stream asking;
struct stand_in_shape { unsigned fewest, most; };
struct stand_in_map { unsigned channels; unsigned position[8]; };
struct stand_in_offered { int kind; struct stand_in_map map; };
static struct stand_in_map offered_maps[4];
static unsigned offered_count;

/* "FEWEST-MOST/MAP/MAP...", or a stereo device when unset. */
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
    while (*end == '/' && offered_count < 4) {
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
    if (mode & own_channels) {
        const char *setting = speakers_setting();
        snprintf(line, sizeof(line), "open %s %d %d", name, direction, mode);
        asked(line);
        stall("ask");
        if (refused("alsa") || (setting && !strcmp(setting, "fail")))
            return -EBUSY;
        *out = &asking;
        return 0;
    }
    setup();
    snprintf(line, sizeof(line), "open %s %d %d", name, direction, mode);
    note(line);
    stall("open");
    if (refused("alsa") || (still_gone() && !lose_shape)) {
        finish("refused");
        return gone ? -ENODEV : -EBUSY;
    }
    stream.dry = 0;
    buffer_frames = rate / 2;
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
    frame_bytes = 2 * (channels ? channels : 2);
    opened_channels = channels;
    buffer_frames = latency / 1000 * (rate / 1000);
    return still_gone() ? -ENODEV : 0;
}

int snd_pcm_hw_params_malloc(struct stand_in_shape **shape)
{
    asked("shape new");
    *shape = calloc(1, sizeof(**shape));
    return *shape ? 0 : -ENOMEM;
}

void snd_pcm_hw_params_free(struct stand_in_shape *shape)
{
    asked("shape free");
    free(shape);
}

int snd_pcm_hw_params_any(struct stand_in_stream *s, struct stand_in_shape *shape)
{
    char line[64];
    if (s != &asking)
        return -EINVAL;
    device_setting(shape);
    snprintf(line, sizeof(line), "channels %u-%u, %u maps", shape->fewest, shape->most, offered_count);
    asked(line);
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
    snprintf(line, sizeof(line), "maps %u", s == &asking ? offered_count : 0);
    asked(line);
    if (s != &asking || !offered_count)
        return NULL;
    struct stand_in_offered **maps = calloc(offered_count + 1, sizeof(*maps));
    for (unsigned i = 0; maps && i < offered_count; ++i) {
        maps[i] = malloc(sizeof(**maps));
        if (maps[i]) {
            maps[i]->kind = 1;
            maps[i]->map = offered_maps[i];
        }
    }
    return maps;
}

void snd_pcm_free_chmaps(struct stand_in_offered **maps)
{
    asked("maps free");
    for (unsigned i = 0; maps && maps[i]; ++i)
        free(maps[i]);
    free(maps);
}

/* The playback device's own map: the offered one of its channels (listed
   in the device's calls), or NULL. */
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
    take(data, (unsigned)frames, buffer_frames);
    return (long)frames;
}

/* What it holds not played yet (not listed: it is asked at every write). */
int snd_pcm_delay(struct stand_in_stream *s, long *frames)
{
    (void)s;
    *frames = (long)ahead();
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
    if (s == &asking) {
        asked("close");
        return 0;
    }
    finish("close");
    return 0;
}

int snd_lib_error_set_handler(void *handler)
{
    note(handler ? "messages quiet" : "messages default");
    return 0;
}

#elif defined(STAND_IN_PULSE)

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
    uint64_t now = now_us();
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

/* The server's main client library's calls the speaker question makes: a
   main loop, a context that connects as the loop turns (ready, or failed
   for "fail" or a refused server, or never for "never"), and the default
   sink's description, given on the next turn after it is asked, then the
   end of the list. The sink is described by the public description's
   first fields. */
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

#elif defined(STAND_IN_WAVE)

/* The block and sample description as output_windows.c gives them. */
struct stand_in_block {
    char *samples;
    uint32_t size, recorded;
    uintptr_t caller;
    uint32_t state, repeats;
    struct stand_in_block *link;
    uintptr_t system;
};
struct stand_in_shape {
    uint16_t kind, channels;
    uint32_t rate, bytes_per_second;
    uint16_t frame_bytes, bits, trailing;
};
/* The state bits: done, prepared, held by the device; the answers: a bad
   argument, still playing, not prepared. */
enum { block_done = 1, block_prepared = 2, block_held = 0x10 };
enum { answer_bad = 11, answer_playing = 33, answer_unprepared = 34 };

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t queued = PTHREAD_COND_INITIALIZER; /* a block written, or the pause ended */
static struct stand_in_block *held[64];
static uint64_t due[64];
static unsigned held_count;
static int running;
static pthread_t player;
static int player_started;
static int token;

/* the wave calls' answers, and the blocks a stuck device kept */
enum { answer_no_device = 2, answer_allocated = 4, answer_no_driver = 6, answer_bad_format = 32 };
static struct stand_in_block *kept[64], kept_as[64];
static unsigned kept_count;
static uint64_t kept_until;

/* A wait on the device's lock until a time on the monotonic clock, or at
   most 10 ms; a write cuts it short. */
static void wait_until(uint64_t when)
{
    uint64_t now = now_us();
    unsigned long us = when > now + 10000 ? 10000 : when > now ? (unsigned long)(when - now) : 0;
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += us / 1000000;
    deadline.tv_nsec += (long)(us % 1000000) * 1000 + 1000;
    if (deadline.tv_nsec >= 1000000000) {
        deadline.tv_nsec -= 1000000000;
        ++deadline.tv_sec;
    }
    pthread_cond_timedwait(&queued, &lock, &deadline);
}

/* The device's own thread marks each block done when its time has come,
   and lists it ("late", microseconds and the frames taken by then) when
   it was held up 20 ms or more past that time. It never ends: so a
   program that unloads this library while it runs (as the output did
   before it kept its library) loses the code from under it within 10 ms. */
static void *play(void *unused)
{
    (void)unused;
    pthread_mutex_lock(&lock);
    for (;;) {
        uint64_t now = now_us();
        if (kept_count && now >= kept_until) {
            /* the stuck device's own late end: its blocks written to */
            for (unsigned i = 0; i < kept_count; ++i) {
                if (memcmp(kept[i], &kept_as[i], sizeof(kept_as[i])))
                    note("kept block changed");
                memset(kept[i]->samples, 0x5a, kept[i]->size);
                kept[i]->state = (kept[i]->state & ~(uint32_t)block_held) | block_done;
            }
            kept_count = 0;
        }
        while (running && !stuck && held_count && !paused && now >= due[0]) {
            if (now - due[0] >= 20000) {
                char line[64];
                snprintf(line, sizeof(line), "late %lu %lu", (unsigned long)(now - due[0]), taken);
                note(line);
            }
            held[0]->state = (held[0]->state & ~(uint32_t)block_held) | block_done;
            memmove(held, held + 1, (held_count - 1) * sizeof(held[0]));
            memmove(due, due + 1, (held_count - 1) * sizeof(due[0]));
            --held_count;
        }
        wait_until(running && held_count && !paused ? due[0] : now + 10000);
    }
    return NULL;
}

unsigned __stdcall stand_in_open(void **device, unsigned which, const struct stand_in_shape *shape, uintptr_t notice,
                                 uintptr_t word, uint32_t flags)
{
    char line[160];
    setup();
    snprintf(line, sizeof(line), "open %u %u %u %u %u %u %u %u %u %u %u", which, shape->kind, shape->channels,
             shape->rate, shape->bytes_per_second, shape->frame_bytes, shape->bits, shape->trailing,
             (unsigned)notice, (unsigned)word, flags);
    note(line);
    frame_bytes = shape->frame_bytes ? shape->frame_bytes : 4;
    if (shape->kind == 0xfffe && shape->trailing >= 22) {
        /* the extended format's 22 bytes, read where the system reads
           them: after the plain format's 18 */
        const unsigned char *more = (const unsigned char *)shape + 18;
        snprintf(line, sizeof(line), "extended %u %lu %02x%02x%02x%02x-%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x",
                 (unsigned)(more[0] | more[1] << 8),
                 (unsigned long)more[2] | (unsigned long)more[3] << 8 | (unsigned long)more[4] << 16 |
                 (unsigned long)more[5] << 24, more[6], more[7], more[8], more[9], more[10], more[11], more[12],
                 more[13], more[14], more[15], more[16], more[17], more[18], more[19], more[20], more[21]);
        note(line);
    }
    stall("open");
    if (refused("wave")) {
        finish("refused");
        return 1;
    }
    if (refused("six") && shape->channels > 2) {
        finish("refused");
        return answer_bad_format;
    }
    lose_setting();
    if (gone && !lose_halfway) {
        if (still_gone()) {
            finish("refused");
            return lose_taken ? answer_allocated : answer_no_device;
        }
        gone = stuck = 0;
    }
    if (!player_started && !pthread_create(&player, NULL, play, NULL)) {
        pthread_detach(player);
        player_started = 1;
    }
    if (!player_started)
        return 1;
    pthread_mutex_lock(&lock);
    held_count = 0;
    paused = 0;
    running = 1;
    pthread_mutex_unlock(&lock);
    *device = &token;
    return 0;
}

unsigned __stdcall stand_in_prepare(void *device, struct stand_in_block *block, unsigned size)
{
    (void)device;
    if (size != sizeof(*block))
        return answer_bad;
    block->state |= block_prepared;
    return 0;
}

unsigned __stdcall stand_in_unprepare(void *device, struct stand_in_block *block, unsigned size)
{
    (void)device;
    if (size != sizeof(*block))
        return answer_bad;
    pthread_mutex_lock(&lock);
    unsigned answer = block->state & block_held ? answer_playing : 0;
    if (!answer)
        block->state &= ~(uint32_t)block_prepared;
    pthread_mutex_unlock(&lock);
    return answer;
}

unsigned __stdcall stand_in_write(void *device, struct stand_in_block *block, unsigned size)
{
    (void)device;
    if (size != sizeof(*block) || held_count == 64)
        return answer_bad;
    if (!(block->state & block_prepared))
        return answer_unprepared;
    held_up();
    if (failing())
        return 1;
    if (lost_now() && !stuck)
        return answer_no_driver;
    pthread_mutex_lock(&lock);
    for (unsigned i = 0; i < kept_count; ++i)
        if (block == kept[i])
            note("kept block given again");
    if (stuck) {
        /* taken, and never played */
        block->state = (block->state & ~(uint32_t)block_done) | block_held;
        held[held_count++] = block;
        pthread_mutex_unlock(&lock);
        return 0;
    }
    ran_dry("dry");
    block->state = (block->state & ~(uint32_t)block_done) | block_held;
    take(NULL, block->size / frame_bytes, 0);
    held[held_count] = block;
    due[held_count++] = play_end;
    pthread_cond_signal(&queued);
    pthread_mutex_unlock(&lock);
    /* recorded outside the lock, so the device's thread never waits for
       the file (only the output's one thread writes) */
    if (frames_file)
        fwrite(block->samples, frame_bytes, block->size / frame_bytes, frames_file);
    return 0;
}

unsigned __stdcall stand_in_reset(void *device)
{
    (void)device;
    if (stuck) {
        note("reset fails");
        return answer_no_driver;
    }
    pthread_mutex_lock(&lock);
    for (unsigned i = 0; i < held_count; ++i)
        held[i]->state = (held[i]->state & ~(uint32_t)block_held) | block_done;
    held_count = 0;
    play_end = now_us();
    paused = 0;
    pthread_mutex_unlock(&lock);
    note("reset");
    return 0;
}

/* A device paused after it played all it had was dry until then. */
unsigned __stdcall stand_in_pause(void *device)
{
    (void)device;
    if (lose_halfway && gone) {
        if (now_us() < gone_until) {
            note("pause fails");
            return answer_no_driver;
        }
        gone = 0;
    }
    pthread_mutex_lock(&lock);
    ran_dry("dry");
    if (!paused) {
        paused = 1;
        paused_at = now_us();
    }
    pthread_mutex_unlock(&lock);
    note("pause");
    return 0;
}

/* What was due after the pause began is due that much later. */
unsigned __stdcall stand_in_restart(void *device)
{
    (void)device;
    pthread_mutex_lock(&lock);
    if (paused) {
        uint64_t shift = now_us() - paused_at;
        for (unsigned i = 0; i < held_count; ++i)
            due[i] += shift;
        if (play_end > paused_at)
            play_end += shift;
        paused = 0;
    }
    pthread_cond_signal(&queued);
    pthread_mutex_unlock(&lock);
    note("restart");
    return 0;
}

unsigned __stdcall stand_in_close(void *device)
{
    (void)device;
    if (stuck && held_count) {
        /* the blocks stay with the device: written to 1.1 s after the
           next one can open, when it plays (the output asks every second) */
        pthread_mutex_lock(&lock);
        memcpy(kept, held, held_count * sizeof(held[0]));
        kept_count = held_count;
        for (unsigned i = 0; i < kept_count; ++i)
            kept_as[i] = *kept[i];
        kept_until = gone_until + 1100000;
        held_count = 0;
        running = 0;
        pthread_mutex_unlock(&lock);
        finish("close fails");
        return answer_playing;
    }
    /* the device's thread stays, and marks nothing more */
    pthread_mutex_lock(&lock);
    running = 0;
    pthread_mutex_unlock(&lock);
    finish("close");
    return 0;
}

/* The component library's four calls the speaker question makes, and its
   three objects: the device list, its default device, and that device's
   audio client, whose mix format is given in memory the caller frees
   with the library's call. Each object's first word points to its table
   of standard calls, each taking the object first; the first three are
   the interface question (refused), a reference more and a reference
   less. The setup and the let-go list what the question left behind:
   objects with references and formats not freed. */
struct stand_in_id { uint32_t first; uint16_t second, third; uint8_t rest[8]; };
struct stand_in_object { void **calls; long references; const char *what; };
static long objects_alive, formats_out;

static void id_text(char *out, size_t size, const struct stand_in_id *id)
{
    snprintf(out, size, "%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x", (unsigned long)id->first,
             id->second, id->third, id->rest[0], id->rest[1], id->rest[2], id->rest[3], id->rest[4], id->rest[5],
             id->rest[6], id->rest[7]);
}

static long __stdcall object_question(struct stand_in_object *self, const struct stand_in_id *id, void **out)
{
    (void)self;
    (void)id;
    *out = NULL;
    return (long)0x80004002;
}

static unsigned long __stdcall object_more(struct stand_in_object *self)
{
    return (unsigned long)++self->references;
}

static unsigned long __stdcall object_less(struct stand_in_object *self)
{
    char line[64];
    long left = --self->references;
    snprintf(line, sizeof(line), "release %s %ld", self->what, left);
    asked(line);
    if (!left)
        --objects_alive;
    return (unsigned long)(left < 0 ? 0 : left);
}

static long __stdcall not_asked(struct stand_in_object *self)
{
    (void)self;
    return (long)0x80004001;
}

static void *client_calls[15], *device_calls[7], *list_calls[8];
static struct stand_in_object list_object = {list_calls, 0, "list"}, device_object = {device_calls, 0, "device"},
                              client_object = {client_calls, 0, "client"};

static void *given(struct stand_in_object *object)
{
    object->references = 1;
    ++objects_alive;
    return object;
}

/* The mix format: "CHANNELS:MASK" gives the extended format with that
   speaker mask (and a plain one with no mask); unset, the stereo pair. */
static long __stdcall client_mix_format(struct stand_in_object *self, void **format)
{
    const char *setting = speakers_setting();
    unsigned channels = 2;
    unsigned long mask = 3;
    (void)self;
    if (setting) {
        char *end;
        channels = (unsigned)strtoul(setting, &end, 10);
        mask = *end == ':' ? strtoul(end + 1, NULL, 16) : 0;
    }
    unsigned char *bytes = calloc(1, 40);
    if (!bytes)
        return (long)0x8007000e;
    bytes[0] = mask ? 0xfe : 1;
    bytes[1] = mask ? 0xff : 0;
    bytes[2] = (unsigned char)channels;
    bytes[4] = (unsigned char)(rate & 0xff);
    bytes[5] = (unsigned char)(rate >> 8);
    bytes[14] = 32;
    if (mask) {
        bytes[16] = 22;
        bytes[18] = 32;
        for (unsigned i = 0; i < 4; ++i)
            bytes[20 + i] = (unsigned char)(mask >> (8 * i));
    }
    ++formats_out;
    *format = bytes;
    asked("mix format");
    return 0;
}

static long __stdcall device_activate(struct stand_in_object *self, const struct stand_in_id *id,
                                      unsigned long places, void *settings, void **out)
{
    char line[128], text[48];
    (void)self;
    id_text(text, sizeof(text), id);
    snprintf(line, sizeof(line), "activate %s %lu %s", text, places, settings ? "settings" : "-");
    asked(line);
    *out = given(&client_object);
    return 0;
}

static long __stdcall list_default(struct stand_in_object *self, int flow, int role, void **out)
{
    const char *setting = speakers_setting();
    char line[64];
    (void)self;
    snprintf(line, sizeof(line), "default device %d %d", flow, role);
    asked(line);
    if (setting && !strcmp(setting, "none")) {
        *out = NULL;
        return (long)0x80070490;
    }
    *out = given(&device_object);
    return 0;
}

static void stand_in_tables(void)
{
    void **tables[3] = {list_calls, device_calls, client_calls};
    unsigned sizes[3] = {8, 7, 15};
    for (unsigned t = 0; t < 3; ++t) {
        tables[t][0] = (void *)object_question;
        tables[t][1] = (void *)object_more;
        tables[t][2] = (void *)object_less;
        for (unsigned i = 3; i < sizes[t]; ++i)
            tables[t][i] = (void *)not_asked;
    }
    list_calls[4] = (void *)list_default;
    device_calls[3] = (void *)device_activate;
    client_calls[8] = (void *)client_mix_format;
}

long __stdcall stand_in_setup(void *reserved, unsigned long model)
{
    char line[64];
    snprintf(line, sizeof(line), "setup %s %lu", reserved ? "reserved" : "-", model);
    asked(line);
    objects_alive = formats_out = 0;
    stand_in_tables();
    return 0;
}

void __stdcall stand_in_let_go(void)
{
    char line[64];
    snprintf(line, sizeof(line), "let go: %ld objects, %ld formats left", objects_alive, formats_out);
    asked(line);
}

long __stdcall stand_in_make(const struct stand_in_id *kind_of, void *outer, unsigned long places,
                             const struct stand_in_id *wanted, void **out)
{
    const char *setting = speakers_setting();
    char line[160], first[48], second[48];
    id_text(first, sizeof(first), kind_of);
    id_text(second, sizeof(second), wanted);
    snprintf(line, sizeof(line), "make %s %s %lu %s", first, second, places, outer ? "outer" : "-");
    asked(line);
    stand_in_tables();
    if (setting && !strcmp(setting, "fail")) {
        *out = NULL;
        return (long)0x80004005;
    }
    *out = given(&list_object);
    return 0;
}

void __stdcall stand_in_free(void *memory)
{
    asked("free format");
    if (memory)
        --formats_out;
    free(memory);
}

#endif
