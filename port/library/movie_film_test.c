/* Plays the named film through the game's film calls with a simulated sound device
   and prints the results for movie_test.py.
   Start at main for the options and repeated runs. Read play for one film
   and step for how the sound device plays its packets.
   By default movie_clock_test.c controls time and thread scheduling.
   With clock=host the program uses the host's clock and threads. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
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
#include "../runtime/disc_files.h"
#include "../runtime/host_input.h"
#include "../runtime/host_waits.h"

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

/* The player asks the runtime for the host's path of a film. Here the game's
   name for it is the host's own. */
int port_host_path(const char *console_path, char *host_path, size_t size);
int port_host_path(const char *console_path, char *host_path, size_t size)
{
    return snprintf(host_path, size, "%s", console_path) < (int)size ? 0 : -1;
}

/* The runtime's side of the buttons that end a film: a button is down.
   Print each change except in orders mode. */
static int orders, film_shown;
void port_gamepad_film(int shown)
{
    film_shown = shown;
    if (orders)
        return;
    printf("shown now=%d\n", shown);
}

int port_gamepad_down(char *text, unsigned size)
{
    snprintf(text, size, "gamepad 1: a (255)");
    return 1;
}

/* ---- a disk that goes away ---- */

/* The linker puts the two calls in front of the film's file layer. */
int __real_port_disc_open(const char *path, struct port_disc_file *file);
long __real_port_disc_read(const struct port_disc_file *file, long long place, void *bytes, size_t size);
int __wrap_port_disc_open(const char *path, struct port_disc_file *file);
long __wrap_port_disc_read(const struct port_disc_file *file, long long place, void *bytes, size_t size);

enum { most_descriptors = 64, look_ms = 100, most_tries = 2 /* PORT_FOUND_AGAIN_MOST (port/runtime/lost_files.h) */ };
static struct {
    int goes, after;      /* whether it goes away, and after which picture; 0 for before the film opens */
    unsigned looks;       /* the player looks for it so often before the answer */
    int stays_away;       /* the answer is that the file is given up */
    int sound_first;      /* the game's thread still reads what the system has in memory: the sound's finds the disk gone */
    pthread_t game;       /* the game's thread */
    int bad_from;         /* with the disk there again, no read from this place on works */
    const char *other;    /* another disk comes back, and has this file by the film's name; null for the same disk */
    int away;
    unsigned looked;      /* so often in this wait */
    unsigned returns, returned[most_descriptors]; /* how often it was back, now and as each file was opened */
    unsigned answers, left;
    unsigned reads, hold_read, read_ms;
    int opened, feeder_file;
    double read_until;
} disk = {.bad_from = -1};

/* No opening works while the disk is away. */
int __wrap_port_disc_open(const char *path, struct port_disc_file *file)
{
    int result;
    if (disk.away) {
        file->descriptor = -1;
        errno = ENOENT;
        return -1;
    }
    result = __real_port_disc_open(disk.returns && disk.other ? disk.other : path, file);
    if (orders)
        disk.opened = file->descriptor;
    if (result == 0)
        disk.returned[file->descriptor % most_descriptors] = disk.returns;
    return result;
}

/* While the disk is away no read works, but with sound_first the game's thread still reads. After the disk returns,
   reads on the old descriptors fail. */
long __wrap_port_disc_read(const struct port_disc_file *file, long long place, void *bytes, size_t size)
{
    if (orders && !pthread_equal(pthread_self(), disk.game) && file->descriptor == disk.feeder_file &&
        ++disk.reads == disk.hold_read) {
        struct timespec delay = {disk.read_ms / 1000, (long)(disk.read_ms % 1000) * 1000000};
        disk.read_until = seconds() + disk.read_ms / 1000.0;
        nanosleep(&delay, NULL);
        disk.read_until = 0;
    }
    if (disk.away && disk.sound_first && pthread_equal(pthread_self(), disk.game))
        return __real_port_disc_read(file, place, bytes, size);
    if (disk.away || file->descriptor < 0 || disk.returned[file->descriptor % most_descriptors] != disk.returns ||
        (disk.returns && disk.bad_from >= 0 && place >= disk.bad_from)) {
        errno = file->descriptor < 0 ? EBADF : EIO;
        return -1;
    }
    return __real_port_disc_read(file, place, bytes, size);
}

/* The runtime's answer after a failed open or read (port/runtime/lost_files.c), as the test's settings want it.
   While the disk is away and fewer than disk.looks looks were made, the film is to wait. After that the file is given up
   (stays_away), or the disk is back. With the disk there, the file may be opened again most_tries times in one wait. */
enum port_disk_answer port_host_disc_wait(struct port_disk_wait *wait, int error)
{
    static const struct timespec moment = {0, look_ms * 1000000};
    if (!disk.goes || !error || (!disk.away && wait->tries >= most_tries))
        return PORT_DISK_FAILS;
    if (disk.away && disk.looked++ < disk.looks) {
        wait->away_drive = 'z';
        nanosleep(&moment, NULL);
        return PORT_DISK_WAITS;
    }
    wait->away_drive = 0;
    ++disk.answers;
    if (disk.stays_away)
        return PORT_DISK_FAILS;
    if (!disk.away)
        ++wait->tries;
    disk.returns += disk.away;
    disk.away = 0;
    return PORT_DISK_BACK;
}

void port_host_disc_wait_left(struct port_disk_wait *wait)
{
    disk.left += wait->away_drive != 0;
    wait->away_drive = 0;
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
    DWORD headroom;  /* hundredths of a decibel off the volume, as in port/sound */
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
    DWORD headroom;  /* of the stream that last took a packet */
    int fail_create, refuse_first, unflushed;
    double closing;
    int played_during_close;
    char levels[4096];
} device = {.lock = PTHREAD_MUTEX_INITIALIZER, .speed = 1.0};
static int the_device; /* what the game would hand over as its sound device */

/* A sound frame holds one 16-bit sample per channel. */
static inline __attribute__((always_inline)) unsigned bytes_per_frame(LPDIRECTSOUNDSTREAM s)
{
    return sizeof(int16_t) * s->channels;
}

static void finish(LPDIRECTSOUNDSTREAM s, DWORD status)
{
    XMEDIAPACKET *p = &s->queue[s->first];
    if (status == 0) {
        if (device.played)
            fwrite(p->pvBuffer, 1, p->dwMaxSize, device.played);
        device.played_frames += p->dwMaxSize / bytes_per_frame(s);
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
    /* A stream left running while close waits on the disk is still audible. */
    if (device.closing && now - device.closing > 0.001 && !s->paused && s->count && device.speed)
        device.played_during_close = 1;
    if (!s->paused && device.speed < 0) {
        while (s->count)
            finish(s, 0);
        s->position = 0;
    } else if (!s->paused && device.speed != 0) {
        double past = now - s->stepped;
        if (sound_output_active() && past > 2)
            past = 0;
        s->position += past * device.speed * s->rate;
        while (s->count) {
            double frames = s->queue[s->first].dwMaxSize / bytes_per_frame(s);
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

/* With the device locked, return every queued packet to the caller as unplayed. */
static void discard_packets(LPDIRECTSOUNDSTREAM s)
{
    while (s->count)
        finish(s, (DWORD)E_FAIL);
}

static void METHOD stream_release(LPDIRECTSOUNDSTREAM s)
{
    pthread_mutex_lock(&device.lock);
    device.unflushed |= s->count != 0;
    discard_packets(s);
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
        in->dwMaxSize % bytes_per_frame(s) == 0 && (!device.refuse_first || device.refused)) {
        s->queue[(s->first + s->count++) % most_packets] = *in;
        if (in->pdwStatus)
            __atomic_store_n(in->pdwStatus, XMEDIAPACKET_STATUS_PENDING, __ATOMIC_RELEASE);
        ++device.packets;
        device.headroom = s->headroom;
        device.frames += in->dwMaxSize / bytes_per_frame(s);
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
    if (orders)
        step(s);
    discard_packets(s);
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
    s->headroom = 600;  /* the device's own start, 6 dB down */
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

ENTRY(IDirectSoundStream_SetHeadroom, 8);
void WINAPI IDirectSoundStream_SetHeadroom(LPDIRECTSOUNDSTREAM s, DWORD headroom)
{
    s->headroom = headroom;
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

/* Adds a line to device.levels: what was set, how many sound frames were in packets played to completion,
   and each output with its level. report_results prints the lines. */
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

enum { max_held_blocks = 16 };

static struct {
    unsigned taken, given, refused, refuse_at, invalid;
    size_t bytes, most;
    void *held[max_held_blocks];
    size_t sizes[max_held_blocks];
} memory;

static void *__stdcall take(unsigned long bytes)
{
    unsigned i;
    void *block;
    if (++memory.taken == memory.refuse_at) {
        ++memory.refused;
        return NULL;
    }
    for (i = 0; i < max_held_blocks && memory.held[i]; ++i)
        ;
    /* three bytes off a boundary, to show that the player sets its own */
    block = i < max_held_blocks ? malloc(bytes + 8) : NULL;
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
    for (i = 0; i < max_held_blocks && memory.held[i] != block; ++i)
        ;
    if (i == max_held_blocks) {
        ++memory.invalid;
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
   After close, it waits up to 20 seconds of real time for joined threads to disappear from /proc before it reports
   extra threads. */
static void holdings(const char *when, int closed)
{
    struct mallinfo2 heap = mallinfo2();
    unsigned threads, look = 0;
    while ((threads = entries("/proc/self/task")) > threads_at_start && closed && look++ < 4000)
        film_host_sleep(5);
    printf("holds %s files=%u threads=%u heap=%zu resident_kb=%ld\n", when, entries("/proc/self/fd"), threads,
           heap.uordblks, resident_kb());
}

/* Stands where an app's link and the Mac's loader put a function of their own: in front of the game's opener. */
static void *__stdcall front_of_opener(void *device)
{
    return sound_opener(device);
}

/* ---- one film played as the game plays it ---- */

static struct {
    const char *path, *played;
    double speed, pass_ms, close_after;
    int with_device, opener_in_front, game_memory, surround, samples, loop, quiet;
    unsigned refuse_at, skip_at, repeat, fade_at, stall_at, delay_change_at, new_delay_ms, asleep_at, asleep_ms;
    long pitch, x, y, surface_rows;
} options = {.speed = 1.0, .with_device = 1, .repeat = 1, .close_after = -1};

enum { guard = 0xa5, edge_rows = 4 };

/* The game's locked texture, made up. allocate_surface fills it with guard bytes, and edge_rows more rows at either end. */
static uint8_t *surface;
static long surface_pitch, surface_rows;

/* Returns 1 if the copy left every byte outside the clipped picture untouched, including the guard rows, and set every
   pixel inside it to full opacity. x and y are the picture's place on the surface. */
static int surface_kept(const struct record *r, long x, long y)
{
    long row, column, span = surface_pitch < 0 ? -surface_pitch : surface_pitch;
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

static void show(const struct record *r, unsigned shown, unsigned number, int skipped_any, double began, int copied)
{
    long cx, cy;
    if (options.quiet)
        return;
    pthread_mutex_lock(&device.lock);
    printf("picture %u number=%u passed=%d copied=%d at=%.4f sound=%.4f kept=%d", shown, number, skipped_any, copied,
           seconds() - began, device.rate ? (double)device.played_frames / device.rate : -1.0,
           surface_kept(r, options.x, options.y));
    pthread_mutex_unlock(&device.lock);
    if (options.samples) {
        printf(" sum=%08x pixels", (unsigned)picture_sum(r, options.x, options.y));
        /* the middle of each square of 16 by 16 pixels, for scene_pixels in movie_test.py */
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

enum { full_gain = 0x8000, rear_gain = 0x5472, fade_steps = 8, frames_per_ms = sound_output_rate / 1000 };
static const unsigned long copy_32bit_high_bit = 0x80000000ul | 3;
static unsigned long speakers[] = {speaker_front_left, speaker_front_right, speaker_rear_left, speaker_rear_right};

/* Set the game's front and optional rear speakers and report both calls. */
static void set_speakers(void *movie)
{
    long gains[] = {full_gain, full_gain, rear_gain, rear_gain};
    unsigned count = options.surround ? 4 : 2;
    printf("outputs %d\n", film_outputs(movie, 0, speakers, count));
    printf("levels %d\n", film_levels(movie, 0, speakers, gains, count));
}

/* Allocate the guarded rows and point surface at the first row in display order.
   Return the start of the allocation for the caller to free, or NULL if allocation fails. */
static uint8_t *allocate_surface(const struct record *r)
{
    long span, rows;
    uint8_t *whole;
    surface_pitch = options.pitch ? options.pitch : (long)r->width * 4;
    surface_rows = options.surface_rows ? options.surface_rows : (long)r->height;
    span = labs(surface_pitch);
    rows = surface_rows + 2 * edge_rows;
    whole = malloc((size_t)(span * rows));
    if (!whole)
        return NULL;
    memset(whole, guard, (size_t)(span * rows));
    surface = whole + (surface_pitch < 0 ? (surface_rows - 1 + edge_rows) * span : edge_rows * span);
    return whole;
}

struct play_times {
    double decode_seconds, advance_and_copy_seconds;
    unsigned steps_with_skips;
};

/* Decode, advance, copy and show one picture. The first picture has no CPU time sample. */
static void play_picture(struct record *movie, unsigned shown, double began, struct play_times *times)
{
    double before = times ? worked() : 0;
    int skipped_any = film_decode(movie);
    double between = times ? worked() : 0;
    film_next(movie);
    int copied = film_copy(movie, surface, surface_pitch, surface_rows, options.x, options.y, copy_32bit_high_bit);
    if (times) {
        times->decode_seconds += between - before;
        times->advance_and_copy_seconds += worked() - between;
        times->steps_with_skips += (unsigned)skipped_any;
    }
    show(movie, shown, movie->last_number, skipped_any, began, copied);
}

/* Apply changes to the device, clock, disk or volume after the requested picture. */
static void apply_playback_events(void *movie, unsigned shown)
{
    if (shown == options.stall_at) {
        pthread_mutex_lock(&device.lock);
        device.speed = 0;
        pthread_mutex_unlock(&device.lock);
    }
    if (options.delay_change_at && shown == options.delay_change_at)
        device.behind = options.new_delay_ms * frames_per_ms;
    if (options.asleep_at && shown == options.asleep_at)
        film_clock_ahead(options.asleep_ms);
    if (disk.goes && (int)shown == disk.after)
        disk.away = 1;
    if (options.fade_at && shown >= options.fade_at && shown < options.fade_at + fade_steps) {
        long level[2];
        level[0] = level[1] = full_gain - (long)(shown - options.fade_at + 1) * (full_gain / fade_steps);
        film_levels(movie, 0, speakers, level, 2);
    }
}

/* Report the whole play and average the timed pictures only. */
static void report_play(const struct record *r, unsigned shown, int finished, double began,
                        const struct play_times *times)
{
    printf("end shown=%u number=%u last=%u finished=%d seconds=%.4f decode_ms=%.4f advance_and_copy_ms=%.4f passed=%u\n", shown,
           r->number, r->last_number, finished, seconds() - began,
           shown > 1 ? times->decode_seconds * 1e3 / (shown - 1) : 0,
           shown > 1 ? times->advance_and_copy_seconds * 1e3 / (shown - 1) : 0, times->steps_with_skips);
}

/* Play one film and show the first picture immediately. Wait before each later picture.
   Return 0 even if the film fails to open so the test can check that result.
   Return 1 if the test cannot allocate the picture surface. */
static int play(void)
{
    double began = seconds();
    struct play_times times = {0};
    unsigned shown = 0;
    int finished = 0;
    uint8_t *whole;
    disk.away = disk.goes && !disk.after;
    disk.game = pthread_self();
    struct record *movie = film_open(options.path, 0);
    printf("open %s\n", movie ? "yes" : "no");
    if (!movie)
        return 0;
    printf("record width=%u height=%u frames=%u number=%u rate=%u divisor=%u\n",
           movie->width, movie->height, movie->frames, movie->number, movie->rate, movie->rate_divisor);
    set_speakers(movie);
    whole = allocate_surface(movie);
    if (!whole)
        return 1;

    play_picture(movie, ++shown, began, NULL);
    for (;;) {
        if (options.pass_ms > 0) {
            struct timespec pause = {0, (long)(options.pass_ms * 1e6)};
            nanosleep(&pause, NULL);
        }
        while (film_wait(movie))
            ;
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
        if (movie->number == movie->frames)
            finished = 1;
        play_picture(movie, ++shown, began, &times);
        apply_playback_events(movie, shown);
    }
    report_play(movie, shown, finished, began, &times);
    holdings("open", 0);
    film_close(movie);
    free(whole);
    return 0;
}

/* Reads the film's path and the options. Returns 0, or 2 for a missing path or an unknown option.
   Playing: skip=N closes the film after N pictures are shown, and close=S after S seconds.
   Both checks come after the wait for the next picture.
   loop=1 plays the film again without closing it the first time it reaches the end.
   repeat=N opens and plays the film N times. Later opens do not restore loop=1.
   pass=MS sleeps that long before each later picture, less than 1000. clock=host uses the host's clock and threads.
   Sound: device=0 gives the player no sound device. front=1 gives it an opener in front of the game's own.
   output=0 turns the sound output off. speed=X plays at X times the rate: 0 stalls, and below 0 a packet ends at once.
   nocreate=1 refuses the stream, and refusefirst=1 refuses the first packet. surround=1 names four speakers.
   stall=N stops the device after picture N. fade=N lowers the front speakers in eight steps starting after picture N.
   Playback events start after picture 2, so fade=1 skips the first step.
   behind= and asleep= are explained below.
   Memory: memory=1 gives the player the made-up game memory, and refuse=N then refuses the allocation number N.
   Surface: pitch= is the bytes from one row to the next, rows= the count of rows, x= and y= the picture's place.
   Output: samples=1 prints a checksum and sample pixels per picture. quiet=1 prints no line for a picture.
   played=FILE keeps the sound from packets the device plays to completion. */
static int parse_options(int argc, char **argv)
{
    int i;
    for (i = 1; i < argc; ++i) {
        const char *a = argv[i], *v = strchr(a, '=');
        if (!v)
            options.path = a;
        else if (!strncmp(a, "speed=", 6))
            options.speed = atof(v + 1);
        else if (!strncmp(a, "stall=", 6))
            options.stall_at = (unsigned)atoi(v + 1);
        else if (!strncmp(a, "output=", 7))
            device.output_off = !atoi(v + 1);
        else if (!strncmp(a, "device=", 7))
            options.with_device = atoi(v + 1);
        else if (!strncmp(a, "front=", 6))
            options.opener_in_front = atoi(v + 1);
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
        else if (!strncmp(a, "behind=", 7)) {
            /* behind=100:20:300 changes the delay from 100 to 300 ms after picture 20 */
            sscanf(v + 1, "%u:%u:%u", &device.behind, &options.delay_change_at, &options.new_delay_ms);
            device.behind *= frames_per_ms;
        } else if (!strncmp(a, "asleep=", 7)) /* asleep=20:600000 advances the test clock ten minutes after picture 20 */
            sscanf(v + 1, "%u:%u", &options.asleep_at, &options.asleep_ms);
        else if (!strncmp(a, "away=", 5)) /* away=20:30 takes the disk away after picture 20 for 30 looks */
            disk.goes = sscanf(v + 1, "%d:%u", &disk.after, &disk.looks) == 2;
        else if (!strncmp(a, "staysaway=", 10))
            disk.stays_away = atoi(v + 1);
        else if (!strncmp(a, "soundfirst=", 11))
            disk.sound_first = atoi(v + 1);
        else if (!strncmp(a, "badfrom=", 8))
            disk.bad_from = atoi(v + 1);
        else if (!strncmp(a, "other=", 6))
            disk.other = v + 1;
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
    return options.path ? 0 : 2;
}

/* Open the optional sample file and register the requested memory and sound callbacks.
   Return 2 if the sample file fails to open and 0 otherwise. */
static int setup_fixture(void)
{
    device.speed = options.speed;
    if (options.played && (device.played = fopen(options.played, "wb")) == NULL)
        return 2;
    if (options.game_memory) {
        memory.refuse_at = options.refuse_at;
        printf("memory set %d\n", BinkSetMemory(take, give));
    }
    if (options.with_device)
        select_sound(options.opener_in_front ? front_of_opener : sound_opener, &the_device);
    return 0;
}

/* Prints the final resource counts, sound settings and memory use for movie_test.py.
   It knows each line by its first word and expects DONE at the end. */
static void report_results(void)
{
    holdings("after", 1);
    printf("device streams=%u open=%u packets=%u refused=%u thrown=%u frames=%llu played=%llu pauses=%u resumes=%u "
           "releases=%u rate=%u channels=%u headroom=%lu\n", device.streams, device.open_streams, device.packets, device.refused,
           device.flushed_packets, (unsigned long long)device.frames, (unsigned long long)device.played_frames,
           device.pauses, device.resumes, device.releases, device.rate, device.channels,
           (unsigned long)device.headroom);
    printf("disk returns=%u answers=%u left=%u\n", disk.returns, disk.answers, disk.left);
    fputs(device.levels, stdout);
    printf("memory taken=%u given=%u refused=%u held=%zu most=%zu\n", memory.taken, memory.given, memory.refused,
           memory.bytes, memory.most);
    if (device.played)
        fclose(device.played);
    printf("DONE\n");
}

/* ---- playback orders from movie_test.py ----
   Start with the first picture on screen. A step may move the game to
   another picture or interrupt either thread. After the last step let the
   game finish, with both the disk and the sound device working again. */
static struct record *current;
static int finished;
static double check_sync_from;
static double may_jump; /* extra seconds the film may skip on its next advance */
static const char *failure;

static void require(int holds, const char *rule)
{
    if (!holds && !failure)
        failure = rule;
}

static void close_film(struct record *movie, unsigned remaining)
{
    unsigned reads = disk.reads, given = memory.given;
    double start = seconds(), until = disk.read_until;
    device.closing = start;
    film_close(movie);
    device.closing = 0;
    require(film_shown == (remaining != 0), "wrong film controls after close");
    require(!device.played_during_close, "sound playing while closing");
    require(disk.reads == reads, "another disk read during close");
    /* The feeder polls a full queue or an absent disk every four ms. */
    require(seconds() < (until > start ? until : start) + 0.005, "close waited longer than one read");
    require(memory.given == given + 2 && !memory.invalid, "memory was not returned once");
    require(device.open_streams == remaining && device.releases + remaining == device.streams &&
            !device.unflushed, "sound left on close");
}

static void start_film(void)
{
    struct record *next = film_open(options.path, 0);
    int sound_file = disk.opened; /* open takes the picture file first, then the sound file */
    if (!next)
        abort();
    if (current)
        close_film(current, 1);
    disk.feeder_file = sound_file;
    disk.read_ms = disk.hold_read = disk.reads = 0;
    current = next;
    finished = 0;
    device.played_frames = 0;
    play_picture(current, 1, 0, NULL);
    may_jump = 0;
}

/* One game poll. As in bink_playback_poll_frame_and_skip, the number
   BEFORE the decode decides whether the next poll closes the film. */
static int poll_film(void)
{
    if (film_wait(current))
        return 0;
    if (finished) {
        require(current->last_number == current->frames, "missing last picture");
        /* Only the host clock can finish a film if no sound can reach the device. */
        require(!device.speed || (!device.played_frames && disk.read_until > seconds()) ||
                device.played_frames == (uint64_t)current->frames * device.rate *
                current->rate_divisor / current->rate, "missing last sound");
        close_film(current, 0);
        current = NULL;
        return 1;
    }
    finished = current->number == current->frames;
    unsigned before = current->last_number;
    play_picture(current, 0, 0, NULL);
    require(current->last_number >= before, "pictures went backwards");
    if (current->last_number != before) {
        require((current->last_number - before - 2.0) * current->rate_divisor / current->rate <= may_jump,
                "pictures jumped ahead");
        may_jump = 0;
    }
    double due = (double)(current->last_number - 1) * current->rate_divisor / current->rate +
                 (double)device.behind / sound_output_rate;
    double sound = (double)device.played_frames / device.rate;
    /* Same one-packet and polling allowances as the uninterrupted film. */
    if (seconds() >= check_sync_from && (device.played_frames || !disk.read_until) && current->last_number != before &&
        due < (double)current->frames * current->rate_divisor / current->rate)
        require(sound >= due - 512.0 / device.rate - 0.001 && sound <= due + 0.002, "sound out of step");
    return 1;
}

static void advance_to(unsigned number)
{
    double end = seconds() + 5;
    while (current && !failure) {
        if (seconds() > end) {
            require(0, "film stuck");
            break;
        }
        if (poll_film() && (!current || current->last_number >= number || disk.away))
            break;
    }
}

static void interrupt_film(char action)
{
    switch (action) {
    case 'n': advance_to(0); break;
    case 'p': advance_to(current->frames - 1); break;
    case 'l': advance_to(current->frames); break;
    case 'h':
        may_jump += device.behind ? 0.2 : 0;
        device.behind = device.behind ? 0 : 200 * frames_per_ms;
        break;
    case 's': may_jump += 1; film_clock_ahead(1000); break;
    case 'z': film_clock_ahead(600000); break;
    case 'd':
        disk.goes = disk.away = 1;
        disk.looked = 0;
        disk.looks = 100;
        advance_to(0);
        break;
    case 'b': disk.looks = 0; advance_to(0); break;
    case 'r': case 't': case 'f': {
        /* Hold the feeder in the first read of the first or last packet. */
        disk.read_ms = action == 'r' ? 150 : action == 't' ? 1450 : 7000;
        disk.hold_read = action == 't' ? 2 * current->frames - 1 : 1;
        struct timespec turn = {0, 0};
        nanosleep(&turn, NULL);
        break;
    }
    case 'u': case 'a':
        /* Start the device before interrupting it, even on picture one. */
        if (current->last_number == 1 && !disk.away)
            poll_film();
        device.speed = 0;
        for (int i = 0; i < (action == 'a' ? 1 : 44) && current; ++i) {
            film_clock_ahead(25);
            poll_film();
        }
        device.speed = 1;
        break;
    case 'o': start_film(); break;
    case 'x':
        close_film(current, 0);
        current = NULL;
        break;
    }
}

/* Each input line starts a fresh replay. Give Python the choices and
   state before finishing, then the verdict including the finish. */
static void play_orders(void)
{
    char path[32];
    uint8_t pixels[16 * 16 * 4];
    surface = pixels;
    surface_pitch = 16 * 4;
    surface_rows = 16;
    options.quiet = 1;
    while (fgets(path, sizeof(path), stdin)) {
        path[strcspn(path, "\n")] = 0;
        failure = NULL;
        check_sync_from = 1e30;
        disk.game = pthread_self();
        disk.away = disk.goes = 0;
        memory.invalid = device.unflushed = device.played_during_close = 0;
        disk.returns = disk.answers = disk.looked = 0;
        device.behind = 0;
        device.levels[0] = 0;
        start_film();
        double start = seconds();
        struct record *previous = current;
        for (char *a = path; *a && !failure; ++a) {
            if (current) {
                previous = current;
                interrupt_film(*a);
            } else {
                film_close(previous);
            }
        }
        check_sync_from = seconds() + 1;
        if (current && !failure) {
            /* The two picture numbers, disk and feeder progress, speaker delay,
               completed sound and elapsed time distinguish the next choices. */
            printf("order %s%s%s%s %u/%u/%d/%u/%u/%u/%u/%llu/%.5f/%.5f ",
                   "xhszuan", finished ? "" : "pl", disk.away ? "b" : "do",
                   disk.reads ? "" : "rtf", current->number, current->last_number, disk.away,
                   disk.returns, disk.reads, disk.read_ms, device.behind,
                   (unsigned long long)device.played_frames, seconds() - start,
                   disk.read_until ? disk.read_until - start : 0);
            disk.looks = 0;
            advance_to(current->frames + 1);
        } else {
            printf("order c closed ");
        }
        if (current) {
            close_film(current, 0);
            current = NULL;
        }
        require(!memory.bytes && !memory.invalid && memory.taken == memory.given, "game memory still held");
        require(!device.open_streams && !film_shown, "film still open");
        puts(failure ? failure : "ok");
    }
}

int main(int argc, char **argv)
{
    unsigned round;
    int status = 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    threads_at_start = entries("/proc/self/task");
    if (argc == 3 && !strcmp(argv[1], "orders")) {
        orders = 1;
        options.path = argv[2];
        BinkSetMemory(take, give);
        select_sound(sound_opener, &the_device);
        play_orders();
        return 0;
    }
    if (parse_options(argc, argv) || setup_fixture())
        return 2;
    for (round = 0; round < options.repeat && !status; ++round) {
        /* For repeated plays, measure the baseline after the first play
           so it includes the decoder libraries that stay loaded. */
        if (round == 1 || options.repeat == 1)
            holdings("before", 1);
        status = play();
    }
    report_results();
    return status;
}
