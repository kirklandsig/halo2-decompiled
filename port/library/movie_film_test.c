/* Plays the named film through the game's film calls with a simulated sound device
   and prints the results for movie_test.py.
   Start at main for the options and repeated runs. Read play for one film
   and step for how the sound device plays its packets.
   By default movie_clock_test.c controls time and thread scheduling.
   With clock=host the program uses the host's clock and threads. */
#define _GNU_SOURCE
#include <dirent.h>
#include <malloc.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../platform/sound_device.h"
#include "../sound/output.h"
#include "movie_clock_test.h"
#include "../runtime/host_input.h"

/* ---- the game's calls ---- */

typedef void *(__stdcall *film_allocate)(unsigned long);
typedef void (__stdcall *film_release)(void *);
int __stdcall BinkSetMemory(film_allocate allocate, film_release release)
    __asm__("?BinkSetMemory@@YGHP6GPAXK@ZP6GXPAX@Z@Z");
void __stdcall select_sound(void *open, void *device) __asm__("?bink_register_sound_opener@@YGXPAX0@Z");
void *__stdcall sound_opener(void *device) __asm__("?bink_on_direct_sound_open@@YGPAXPAX@Z");
void *__stdcall film_open(const char *name, unsigned long flags) __asm__("?bink_open_movie@@YGPAXPBDK@Z");
int __stdcall film_outputs(void *movie, unsigned long track, unsigned long *bins, unsigned long count)
    __asm__("?bink_track_set_mix_bins@@YGHPAXKPAKK@Z");
int __stdcall film_levels(void *movie, unsigned long track, unsigned long *bins, long *volumes, unsigned long count)
    __asm__("?bink_track_set_bin_volumes@@YGHPAXKPAKPAJK@Z");
int __stdcall film_wait(void *movie) __asm__("?bink_is_frame_pending@@YGHPAX@Z");
int __stdcall film_decode(void *movie) __asm__("?bink_decode_current_frame@@YGHPAX@Z");
void __stdcall film_next(void *movie) __asm__("?bink_advance_movie_frame@@YGXPAX@Z");
int __stdcall film_copy(void *movie, void *destination, long pitch, long height, long x, long y, unsigned long flags)
    __asm__("?bink_copy_decoded_frame@@YGHPAX0JJJJK@Z");
void __stdcall film_close(void *movie) __asm__("?bink_close_decoder@@YGXPAX@Z");

/* what the game reads at the handle */
struct record { uint32_t width, height, frames, number, last_number, rate, rate_divisor; };

static double seconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec * 1e-9;
}

/* The processor time this thread has used: what a step costs, however many
   other programs the host has to run meanwhile. */
static double worked(void)
{
    struct timespec used;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &used);
    return (double)used.tv_sec + (double)used.tv_nsec * 1e-9;
}

/* The player opens a film by the game's name for it through this call of
   the compiler layer's; here the name is the host's own. */
FILE *port_fopen(const char *name, const char *mode);
FILE *port_fopen(const char *name, const char *mode)
{
    return fopen(name, mode);
}

/* The runtime's side of the buttons that end a film: what it is told is
   printed, and a button is down. */
void port_gamepad_film(int shown)
{
    printf("shown now=%d\n", shown);
}

int port_gamepad_down(char *text, unsigned size)
{
    snprintf(text, size, "gamepad 1: a (255)");
    return 1;
}

/* ---- a made-up sound device ---- */

/* The device advances only when called. It plays at speed times the
   stream's rate. Zero stalls playback and a negative speed finishes
   packets immediately. With output active it ignores gaps over two
   seconds, as port/sound/mixer.c does with its clock thread running.
   Optionally save the played samples. */
enum { most_packets = 512 };
#define METHOD __attribute__((thiscall))
struct stream_calls {
    void *unused0;
    void (METHOD *release)(LPDIRECTSOUNDSTREAM);
    void *unused2;
    HRESULT (METHOD *status)(LPDIRECTSOUNDSTREAM, DWORD *);
    HRESULT (METHOD *submit)(LPDIRECTSOUNDSTREAM, XMEDIAPACKET *, XMEDIAPACKET *);
    void (METHOD *discontinuity)(LPDIRECTSOUNDSTREAM);
    void (METHOD *flush)(LPDIRECTSOUNDSTREAM);
};
struct IDirectSoundStream {
    const struct stream_calls *calls;
    unsigned channels, rate, capacity;
    XMEDIAPACKET queue[most_packets];
    unsigned first, count;
    int paused;
    double position; /* frames into the first packet */
    double stepped;
};
static struct {
    pthread_mutex_t lock;
    int output_off;
    double speed;
    unsigned behind; /* frames of 48,000 a second that its host has still to play */
    FILE *played;
    unsigned streams, open_streams, packets, refused, flushed_packets, pauses, resumes, releases;
    uint64_t frames, played_frames;
    unsigned rate, channels;
    int fail_create, refuse_first;
    char levels[4096];
} device = {.lock = PTHREAD_MUTEX_INITIALIZER, .speed = 1.0};
static int the_device; /* what the game would hand over as its sound device */

static void finish(LPDIRECTSOUNDSTREAM s, DWORD status)
{
    XMEDIAPACKET *p = &s->queue[s->first];
    if (status == 0) {
        if (device.played)
            fwrite(p->pvBuffer, 1, p->dwMaxSize, device.played);
        device.played_frames += p->dwMaxSize / (2 * s->channels);
    } else {
        ++device.flushed_packets;
    }
    if (p->pdwCompletedSize)
        *p->pdwCompletedSize = status ? 0 : p->dwMaxSize;
    if (p->pdwStatus)
        __atomic_store_n(p->pdwStatus, status, __ATOMIC_RELEASE);
    s->first = (s->first + 1) % most_packets;
    --s->count;
}

/* Advance the stream to the current time and finish each packet it has played.
   The caller holds the device lock. */
static void step(LPDIRECTSOUNDSTREAM s)
{
    double now = seconds();
    if (!s->paused && device.speed != 0) {
        double past = now - s->stepped;
        if (sound_output_active() && past > 2)
            past = 0;
        s->position += device.speed < 0 ? 1e12 : past * device.speed * s->rate;
        while (s->count) {
            double frames = s->queue[s->first].dwMaxSize / (2 * s->channels);
            if (s->position < frames)
                break;
            s->position -= frames;
            finish(s, 0);
        }
        if (!s->count)
            s->position = 0; /* run dry: it waits for sound */
    }
    s->stepped = now;
}

static void METHOD stream_release(LPDIRECTSOUNDSTREAM s)
{
    pthread_mutex_lock(&device.lock);
    while (s->count)
        finish(s, (DWORD)E_FAIL);
    ++device.releases;
    --device.open_streams;
    pthread_mutex_unlock(&device.lock);
    free(s);
}

static HRESULT METHOD stream_status(LPDIRECTSOUNDSTREAM s, DWORD *out)
{
    pthread_mutex_lock(&device.lock);
    step(s);
    *out = (s->count < s->capacity ? DSSTREAMSTATUS_READY : 0) | (s->paused ? DSSTREAMSTATUS_PAUSED : 0);
    pthread_mutex_unlock(&device.lock);
    return S_OK;
}

static HRESULT METHOD stream_submit(LPDIRECTSOUNDSTREAM s, XMEDIAPACKET *in, XMEDIAPACKET *out)
{
    HRESULT result = E_FAIL;
    pthread_mutex_lock(&device.lock);
    step(s);
    if (in && !out && in->pvBuffer && in->dwMaxSize && s->count < s->capacity && s->count < most_packets &&
        in->dwMaxSize % (2 * s->channels) == 0 && (!device.refuse_first || device.refused)) {
        s->queue[(s->first + s->count++) % most_packets] = *in;
        if (in->pdwStatus)
            __atomic_store_n(in->pdwStatus, XMEDIAPACKET_STATUS_PENDING, __ATOMIC_RELEASE);
        ++device.packets;
        device.frames += in->dwMaxSize / (2 * s->channels);
        result = S_OK;
        step(s);
    } else {
        ++device.refused;
    }
    pthread_mutex_unlock(&device.lock);
    return result;
}

static void METHOD stream_discontinuity(LPDIRECTSOUNDSTREAM s)
{
    (void)s;
}

static void METHOD stream_flush(LPDIRECTSOUNDSTREAM s)
{
    pthread_mutex_lock(&device.lock);
    while (s->count)
        finish(s, (DWORD)E_FAIL);
    s->position = 0;
    pthread_mutex_unlock(&device.lock);
}

static const struct stream_calls stream_calls = {NULL, stream_release, NULL, stream_status, stream_submit,
                                                 stream_discontinuity, stream_flush};

int sound_output_active(void)
{
    return !device.output_off;
}

/* Output delay in frames at 48,000 Hz, regardless of the film's sample rate. */
unsigned sound_output_behind(void)
{
    return device.behind;
}

#define ENTRY(name, bytes) __typeof__(name) name __asm__("_" #name "@" #bytes)
ENTRY(IDirectSound_CreateSoundStream, 16);
HRESULT WINAPI IDirectSound_CreateSoundStream(LPDIRECTSOUND sound, const DSSTREAMDESC *desc,
                                              LPDIRECTSOUNDSTREAM *out, void *outer)
{
    LPDIRECTSOUNDSTREAM s;
    (void)outer;
    *out = NULL;
    if ((void *)sound != (void *)&the_device || device.fail_create || !desc->lpwfxFormat ||
        desc->lpwfxFormat->wFormatTag != WAVE_FORMAT_PCM || desc->lpwfxFormat->wBitsPerSample != 16 ||
        !desc->dwMaxAttachedPackets || desc->lpfnCallback)
        return E_FAIL;
    s = calloc(1, sizeof(*s));
    if (!s)
        return E_FAIL;
    s->calls = &stream_calls;
    s->channels = desc->lpwfxFormat->nChannels;
    s->rate = desc->lpwfxFormat->nSamplesPerSec;
    s->capacity = desc->dwMaxAttachedPackets;
    s->stepped = seconds();
    pthread_mutex_lock(&device.lock);
    ++device.streams;
    ++device.open_streams;
    device.rate = s->rate;
    device.channels = s->channels;
    pthread_mutex_unlock(&device.lock);
    *out = s;
    return S_OK;
}

ENTRY(IDirectSoundStream_Pause, 8);
void WINAPI IDirectSoundStream_Pause(LPDIRECTSOUNDSTREAM s, DWORD pause)
{
    pthread_mutex_lock(&device.lock);
    step(s);
    s->paused = pause != DSSTREAMPAUSE_RESUME;
    if (s->paused)
        ++device.pauses;
    else
        ++device.resumes;
    pthread_mutex_unlock(&device.lock);
}

/* the outputs and their levels, as they were set and when in the sound */
static void note_levels(const char *what, const DSMIXBINS *bins)
{
    size_t used;
    DWORD i;
    pthread_mutex_lock(&device.lock);
    used = strlen(device.levels);
    used += (size_t)snprintf(device.levels + used, sizeof(device.levels) - used, "%s %llu", what,
                             (unsigned long long)device.played_frames);
    for (i = 0; i < bins->dwMixBinCount && used < sizeof(device.levels) - 40; ++i)
        used += (size_t)snprintf(device.levels + used, sizeof(device.levels) - used, " %lu:%ld",
                                 (unsigned long)bins->lpMixBinVolumePairs[i].dwMixBin,
                                 (long)bins->lpMixBinVolumePairs[i].lVolume);
    snprintf(device.levels + used, sizeof(device.levels) - used, "\n");
    pthread_mutex_unlock(&device.lock);
}

ENTRY(IDirectSoundStream_SetMixBins, 8);
void WINAPI IDirectSoundStream_SetMixBins(LPDIRECTSOUNDSTREAM s, const DSMIXBINS *bins)
{
    (void)s;
    note_levels("outputs", bins);
}

ENTRY(IDirectSoundStream_SetMixBinVolumes, 8);
void WINAPI IDirectSoundStream_SetMixBinVolumes(LPDIRECTSOUNDSTREAM s, const DSMIXBINS *bins)
{
    (void)s;
    note_levels("levels", bins);
}

/* ---- the game's memory, made up: counted, and refusing on request ---- */

static struct {
    unsigned taken, given, refused, refuse_at;
    size_t bytes, most;
    void *held[16];
    size_t sizes[16];
} memory;

static void *__stdcall take(unsigned long bytes)
{
    unsigned i;
    void *block;
    if (++memory.taken == memory.refuse_at) {
        ++memory.refused;
        return NULL;
    }
    for (i = 0; i < 16 && memory.held[i]; ++i)
        ;
    /* three bytes off a boundary, to show that the player sets its own */
    block = i < 16 ? malloc(bytes + 8) : NULL;
    if (!block) {
        ++memory.refused;
        return NULL;
    }
    memset(block, 0xcd, bytes + 8);
    memory.held[i] = (char *)block + 3;
    memory.sizes[i] = bytes;
    memory.bytes += bytes;
    if (memory.bytes > memory.most)
        memory.most = memory.bytes;
    return memory.held[i];
}

static void __stdcall give(void *block)
{
    unsigned i;
    for (i = 0; i < 16 && memory.held[i] != block; ++i)
        ;
    if (i == 16) {
        printf("memory given back that was not taken\n");
        return;
    }
    ++memory.given;
    memory.bytes -= memory.sizes[i];
    memory.held[i] = NULL;
    free((char *)block - 3);
}

/* ---- what the process holds ---- */

static unsigned entries(const char *folder)
{
    DIR *list = opendir(folder);
    unsigned count = 0;
    if (!list)
        return 0;
    while (readdir(list))
        ++count;
    closedir(list);
    return count;
}

static long resident_kb(void)
{
    FILE *status = fopen("/proc/self/status", "r");
    char line[256];
    long kb = -1;
    while (status && fgets(line, sizeof(line), status))
        if (!strncmp(line, "VmRSS:", 6))
            kb = strtol(line + 6, NULL, 10);
    if (status)
        fclose(status);
    return kb;
}

static unsigned threads_at_start;

/* Reports the entry counts in /proc/self/fd and /proc/self/task and the process's memory use.
   After close, it gives joined threads time to disappear from /proc before reporting extra threads. */
static void holdings(const char *when, int closed)
{
    struct mallinfo2 heap = mallinfo2();
    unsigned threads, look = 0;
    while ((threads = entries("/proc/self/task")) > threads_at_start && closed && look++ < 4000)
        film_host_sleep(5);
    printf("holds %s files=%u threads=%u heap=%zu resident_kb=%ld\n", when, entries("/proc/self/fd"), threads,
           heap.uordblks, resident_kb());
}

/* ---- one film played as the game plays it ---- */

static struct {
    const char *path, *played;
    double speed, pass_ms, close_after;
    int with_device, game_memory, surround, samples, loop, quiet;
    unsigned refuse_at, skip_at, repeat, fade_at, away_at, away_ms, asleep_at, asleep_ms;
    long pitch, x, y, surface_rows;
} options = {.speed = 1.0, .with_device = 1, .repeat = 1, .close_after = -1};

enum { guard = 0xa5, edge_rows = 4 };

/* Simulate the game's locked texture. Check that the copy leaves every
   byte outside the clipped picture untouched, including the guard rows,
   and sets every pixel inside it to full opacity. */
static uint8_t *surface;
static long surface_pitch, surface_rows;

static int surface_kept(const struct record *r, long x, long y)
{
    long row, column, span = surface_pitch < 0 ? -surface_pitch : surface_pitch;
    const uint8_t *top = surface - (surface_pitch < 0 ? (surface_rows - 1 + edge_rows) * span : edge_rows * span);
    for (row = -edge_rows; row < surface_rows + edge_rows; ++row) {
        const uint8_t *bytes = surface + row * surface_pitch;
        long film_row = row - y;
        for (column = 0; column < span; ++column) {
            long pixel = column / 4 - x;
            int inside = row >= 0 && row < surface_rows && film_row >= 0 && film_row < (long)r->height &&
                         pixel >= 0 && pixel < (long)r->width && column / 4 < span / 4;
            if (!inside && bytes[column] != guard)
                return 0;
            if (inside && column % 4 == 3 && bytes[column] != 255)
                return 0;
        }
    }
    (void)top;
    return 1;
}

/* Compute a checksum of the visible pixels, row by row from the top.
   Pixel order affects the checksum, but different pictures can give the same result. */
static uint32_t picture_sum(const struct record *r, long x, long y)
{
    long row, column, columns = labs(surface_pitch) / 4;
    uint32_t sum = 2166136261u, pixel;
    for (row = y < 0 ? 0 : y; row < surface_rows && row < y + (long)r->height; ++row)
        for (column = x < 0 ? 0 : x; column < columns && column < x + (long)r->width; ++column) {
            memcpy(&pixel, surface + row * surface_pitch + column * 4, sizeof(pixel));
            sum = (sum ^ pixel) * 16777619u;
        }
    return sum;
}

static void show(const struct record *r, unsigned shown, unsigned number, int passed, double began, int copied)
{
    long cx, cy;
    if (options.quiet)
        return;
    pthread_mutex_lock(&device.lock);
    printf("picture %u number=%u passed=%d copied=%d at=%.4f sound=%.4f kept=%d", shown, number, passed, copied,
           seconds() - began, device.rate ? (double)device.played_frames / device.rate : -1.0,
           surface_kept(r, options.x, options.y));
    pthread_mutex_unlock(&device.lock);
    if (options.samples) {
        printf(" sum=%08x pixels", (unsigned)picture_sum(r, options.x, options.y));
        for (cy = 8; cy < (long)r->height; cy += 16)
            for (cx = 8; cx < (long)r->width; cx += 16) {
                long row = cy + options.y, column = cx + options.x;
                const uint8_t *p = surface + row * surface_pitch + column * 4;
                if (row < 0 || row >= surface_rows || column < 0 || column * 4 + 3 >= labs(surface_pitch))
                    printf(" -");
                else
                    printf(" %02x%02x%02x", p[2], p[1], p[0]);
            }
    }
    printf("\n");
}

static int play(void)
{
    static unsigned long two[2] = {0, 1}, four[4] = {0, 1, 4, 5};
    static long speaker_levels[4] = {0x8000, 0x8000, 0x5472, 0x5472};
    double began = seconds(), decode_seconds = 0, copy_seconds = 0;
    unsigned shown = 0, decodes = 0, passed_total = 0;
    void *movie;
    struct record *r;
    long span, rows;
    int due = 0, finished = 0, copied, passed;
    uint8_t *whole;

    movie = film_open(options.path, 0);
    printf("open %s\n", movie ? "yes" : "no");
    if (!movie)
        return 0;
    r = movie;
    printf("record width=%u height=%u frames=%u number=%u rate=%u divisor=%u\n", r->width, r->height, r->frames,
           r->number, r->rate, r->rate_divisor);
    printf("outputs %d\n", film_outputs(movie, 0, options.surround ? four : two, options.surround ? 4 : 2));
    printf("levels %d\n", film_levels(movie, 0, options.surround ? four : two,
                                     speaker_levels, options.surround ? 4 : 2));

    surface_pitch = options.pitch ? options.pitch : (long)r->width * 4;
    surface_rows = options.surface_rows ? options.surface_rows : (long)r->height;
    span = labs(surface_pitch);
    rows = surface_rows + 2 * edge_rows;
    whole = malloc((size_t)(span * rows));
    if (!whole)
        return 1;
    memset(whole, guard, (size_t)(span * rows));
    surface = whole + (surface_pitch < 0 ? (surface_rows - 1 + edge_rows) * span : edge_rows * span);

    /* as the game does on opening: the first picture at once */
    passed = film_decode(movie);
    film_next(movie);
    copied = film_copy(movie, surface, surface_pitch, surface_rows, options.x, options.y, 3 | 0x80000000ul);
    show(r, ++shown, r->last_number, passed, began, copied);
    ++decodes;
    for (;;) {
        if (due) {
            double before = worked(), between;
            passed = film_decode(movie);
            between = worked();
            film_next(movie);
            copied = film_copy(movie, surface, surface_pitch, surface_rows, options.x, options.y, 3 | 0x80000000ul);
            decode_seconds += between - before;
            copy_seconds += worked() - between;
            ++decodes;
            passed_total += (unsigned)passed;
            show(r, ++shown, r->last_number, passed, began, copied);
            if (options.away_at && shown == options.away_at)
                device.behind = options.away_ms * 48;
            if (options.asleep_at && shown == options.asleep_at)
                film_clock_ahead(options.asleep_ms);
            if (options.fade_at && shown >= options.fade_at && shown < options.fade_at + 8) {
                long level[2];
                level[0] = level[1] = 0x8000 - (long)(shown - options.fade_at + 1) * 0x1000;
                film_levels(movie, 0, two, level, 2);
            }
        }
        if (options.pass_ms > 0) {
            struct timespec pause = {0, (long)(options.pass_ms * 1e6)};
            nanosleep(&pause, NULL);
        }
        while (film_wait(movie))
            ;
        due = 1;
        if ((options.skip_at && shown >= options.skip_at) || finished ||
            (options.close_after >= 0 && seconds() - began >= options.close_after)) {
            if (!finished || !options.loop)
                break;
            finished = 0;
            options.loop = 0;
            printf("round\n");
        }
        /* The number is for the next decode. Show the last picture
           before acting on finished at the next poll. */
        if (r->number == r->frames)
            finished = 1;
    }
    printf("end shown=%u number=%u last=%u finished=%d seconds=%.4f decode_ms=%.4f copy_ms=%.4f passed=%u\n", shown,
           r->number, r->last_number, finished, seconds() - began,
           decodes > 1 ? decode_seconds * 1e3 / (decodes - 1) : 0,
           decodes > 1 ? copy_seconds * 1e3 / (decodes - 1) : 0, passed_total);
    holdings("open", 0);
    film_close(movie);
    free(whole);
    return 0;
}

int main(int argc, char **argv)
{
    unsigned round;
    int i, status = 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    threads_at_start = entries("/proc/self/task");
    for (i = 1; i < argc; ++i) {
        const char *a = argv[i], *v = strchr(a, '=');
        if (!v)
            options.path = a;
        else if (!strncmp(a, "speed=", 6))
            options.speed = atof(v + 1);
        else if (!strncmp(a, "output=", 7))
            device.output_off = !atoi(v + 1);
        else if (!strncmp(a, "device=", 7))
            options.with_device = atoi(v + 1);
        else if (!strncmp(a, "memory=", 7))
            options.game_memory = atoi(v + 1);
        else if (!strncmp(a, "refuse=", 7))
            options.refuse_at = (unsigned)atoi(v + 1);
        else if (!strncmp(a, "skip=", 5))
            options.skip_at = (unsigned)atoi(v + 1);
        else if (!strncmp(a, "close=", 6))
            options.close_after = atof(v + 1);
        else if (!strncmp(a, "repeat=", 7))
            options.repeat = (unsigned)atoi(v + 1);
        else if (!strncmp(a, "pass=", 5))
            options.pass_ms = atof(v + 1);
        else if (!strncmp(a, "pitch=", 6))
            options.pitch = atol(v + 1);
        else if (!strncmp(a, "x=", 2))
            options.x = atol(v + 1);
        else if (!strncmp(a, "y=", 2))
            options.y = atol(v + 1);
        else if (!strncmp(a, "rows=", 5))
            options.surface_rows = atol(v + 1);
        else if (!strncmp(a, "surround=", 9))
            options.surround = atoi(v + 1);
        else if (!strncmp(a, "samples=", 8))
            options.samples = atoi(v + 1);
        else if (!strncmp(a, "loop=", 5))
            options.loop = atoi(v + 1);
        else if (!strncmp(a, "fade=", 5))
            options.fade_at = (unsigned)atoi(v + 1);
        else if (!strncmp(a, "behind=", 7)) /* behind=100:20:300 changes the delay from 100 to 300 ms after picture 20 */
            sscanf(v + 1, "%u:%u:%u", &device.behind, &options.away_at, &options.away_ms),
            device.behind *= 48;
        else if (!strncmp(a, "asleep=", 7)) /* asleep=20:600000 advances the clock ten minutes after picture 20 */
            sscanf(v + 1, "%u:%u", &options.asleep_at, &options.asleep_ms);
        else if (!strcmp(a, "clock=host"))
            film_clock_host();
        else if (!strncmp(a, "quiet=", 6))
            options.quiet = atoi(v + 1);
        else if (!strncmp(a, "played=", 7))
            options.played = v + 1;
        else if (!strncmp(a, "refusefirst=", 12))
            device.refuse_first = atoi(v + 1);
        else if (!strncmp(a, "nocreate=", 9))
            device.fail_create = atoi(v + 1);
        else {
            fprintf(stderr, "what is %s\n", a);
            return 2;
        }
    }
    if (!options.path)
        return 2;
    device.speed = options.speed;
    if (options.played && (device.played = fopen(options.played, "wb")) == NULL)
        return 2;
    if (options.game_memory) {
        memory.refuse_at = options.refuse_at;
        printf("memory set %d\n", BinkSetMemory(take, give));
    }
    if (options.with_device)
        select_sound(sound_opener, &the_device);
    for (round = 0; round < options.repeat && !status; ++round) {
        /* For repeated plays, measure the baseline after the first play
           so it includes the decoder libraries that stay loaded. */
        if (round == 1 || options.repeat == 1)
            holdings("before", 1);
        status = play();
    }
    holdings("after", 1);
    printf("device streams=%u open=%u packets=%u refused=%u thrown=%u frames=%llu played=%llu pauses=%u resumes=%u "
           "releases=%u rate=%u channels=%u\n", device.streams, device.open_streams, device.packets, device.refused,
           device.flushed_packets, (unsigned long long)device.frames, (unsigned long long)device.played_frames,
           device.pauses, device.resumes, device.releases, device.rate, device.channels);
    fputs(device.levels, stdout);
    printf("memory taken=%u given=%u refused=%u held=%zu most=%zu\n", memory.taken, memory.given, memory.refused,
           memory.bytes, memory.most);
    if (device.played)
        fclose(device.played);
    printf("DONE\n");
    return status;
}
