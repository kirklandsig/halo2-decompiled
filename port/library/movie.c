/* Plays the game's films and copies their pictures to textures.
   Start at bink_open_movie. For each picture the game calls bink_decode_current_frame,
   bink_advance_movie_frame and bink_copy_decoded_frame, in that order.
   It polls bink_is_frame_pending before the next picture.
   film_file.h reads the film file and movie_decoder.h decodes its packets.
   A feeder thread queues sound. The game thread times the pictures by
   the sound the player hears, or by the host clock for a silent film. */
#ifdef __linux__
#define _GNU_SOURCE /* a thread's name */
#endif
#include <dlfcn.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../compat/symbol_names.h"
#include "../platform/sound_device.h"
#include "../runtime/host_faults.h"
#include "../sound/output.h"
#include "../runtime/host_input.h"
#include "film_file.h"
#include "movie_decoder.h"

#define FILM_DEVICE_CALL(name, bytes) extern __typeof__(name) name PORT_SYMBOL(name, "_" #name "@" #bytes) FILM_OPTIONAL
FILM_DEVICE_CALL(IDirectSound_CreateSoundStream, 16);
FILM_DEVICE_CALL(IDirectSoundStream_Pause, 8);
FILM_DEVICE_CALL(IDirectSoundStream_SetMixBins, 8);
FILM_DEVICE_CALL(IDirectSoundStream_SetMixBinVolumes, 8);
extern __typeof__(port_host_fault_stack) port_host_fault_stack FILM_OPTIONAL;
extern __typeof__(sound_output_active) sound_output_active FILM_OPTIONAL;
extern __typeof__(sound_output_behind) sound_output_behind FILM_OPTIONAL;
extern __typeof__(port_gamepad_film) port_gamepad_film FILM_OPTIONAL;
extern __typeof__(port_gamepad_down) port_gamepad_down FILM_OPTIONAL;

/* Keep the unused entries so the stream methods occupy the same
   slots as in the game. On x86 each call takes the stream in ECX. */
#define FILM_METHOD __attribute__((thiscall))
struct film_stream_calls {
    void *unused0;
    void (FILM_METHOD *release)(LPDIRECTSOUNDSTREAM);
    void *unused2;
    HRESULT (FILM_METHOD *status)(LPDIRECTSOUNDSTREAM, DWORD *);
    HRESULT (FILM_METHOD *submit)(LPDIRECTSOUNDSTREAM, XMEDIAPACKET *, XMEDIAPACKET *);
    void (FILM_METHOD *discontinuity)(LPDIRECTSOUNDSTREAM);
    void (FILM_METHOD *flush)(LPDIRECTSOUNDSTREAM);
};
#ifdef __aarch64__
/* The stream and its table both begin with four-byte addresses. */
#define film_stream_call(stream, member) \
	PORT_LOAD(__typeof__(((struct film_stream_calls *)0)->member), \
		PORT_LOAD(const DWORD *, *(const DWORD *)(stream))[offsetof(struct film_stream_calls, member) / sizeof(void *)])
#else
#define film_stream_call(stream, member) ((*(const struct film_stream_calls *const *)(stream))->member)
#endif

/* The game reads six of these seven numbers directly through the handle.
   Picture numbers start at 1. The file index starts at 0. */
struct film_record {
    uint32_t width, height, frames, number, last_number, rate, rate_divisor;
};

/* Each slot holds one packet for the sound device. A packet from the
   file may fill several slots. Short slots give the picture clock
   frequent updates, and the whole queue can absorb a long delay. */
enum { film_slots = 128, film_slot_frames = 512 };
/* Limit catch-up work so the game can poll the buttons between steps. */
enum { film_skip_limit = 30 };
enum { film_slot_poll_ns = 4000000, film_picture_poll_ns = 1000000 };
#define FILM_MAX_STALL_SECONDS_PER_POLL 0.05
#define FILM_SLEEP_THRESHOLD_SECONDS 0.002
/* Seconds of slack beyond one packet and of waiting for a stalled device. */
#define FILM_CLOCK_SLACK 0.010
#define FILM_DEVICE_PATIENCE 1.0
/* Longer than this between two looks, the PC slept or the program was held.
   With its clock thread running, the mixer leaves such a time out too (port/sound/mixer.c). */
#define FILM_ASLEEP 2.0
/* The low flag bits select 32-bit pixels, blue first. */
enum { film_surface_32 = 3 };

struct film {
    struct film_record record; /* first: the game reads it at the handle */
    void *block, *buffers_block; /* original addresses before alignment */
    void (__stdcall *release)(void *);
    int from_game, lock_ready;
    char name[96];
    struct film_file file;
    struct film_decoder pictures, sounds;
    struct film_picture picture; /* the last one decoded */
    uint8_t *picture_buffer, *sound_buffer;
    uint32_t decoded;            /* the pictures decoded so far */
    uint32_t skipped;            /* pictures skipped by the last step */
    int have_picture, copied, ended, wrapped;
    int luma[256], red[256], green_u[256], green_v[256], blue[256];

    /* Seconds on the game thread. Only the host timestamps are absolute. */
    int running, device_stalled;
    double mix_time, heard, last_update, period, opened;
    double waited;               /* for the sound device to finish a packet */
    uint64_t last_played;

    /* Sound queue shared by the game thread and the feeder. */
    LPDIRECTSOUNDSTREAM stream;
    unsigned channels;
    int16_t *slots;
    DWORD status[film_slots];
    uint32_t slot_frames[film_slots];
    DSMIXBINVOLUMEPAIR outputs[8];
    unsigned output_count;
    pthread_t feeder;
    int feeder_started;
    int16_t *filling; /* Only the feeder writes the current slot. */
    unsigned filled;
    uint64_t frames_received; /* includes silence for damaged packets */
    unsigned packet_frames;   /* the last packet's */
    pthread_mutex_t lock;    /* guards what follows, between the two threads */
    int stop, feeder_done;
    unsigned first, pending; /* the oldest slot the device has, and how many */
    uint64_t played;         /* the frames of the slots the device has finished */
};

/* ---- Registration and open handles ---- */

typedef void *(__stdcall *film_allocate)(DWORD);
typedef void (__stdcall *film_release)(void *);
static film_allocate film_allocator;
static film_release film_releaser;
static void *film_sound_opener, *film_sound_device;

/* Only dereference handles in this table. Closing a film removes its handle. */
enum { film_handle_limit = 4 };
static struct film *film_open[film_handle_limit];
static pthread_mutex_t film_open_lock = PTHREAD_MUTEX_INITIALIZER;

/* Replace the first slot that holds before while holding the lock.
   Return 1 if a slot matches and 0 otherwise. NULL denotes a free slot.
   Pass the same handle twice to test whether it is open. */
static int film_replace_handle(struct film *before, struct film *film)
{
    unsigned i;
    int found = 0;
    pthread_mutex_lock(&film_open_lock);
    for (i = 0; i < film_handle_limit && !found; ++i) {
        if (film_open[i] == before) {
            film_open[i] = film;
            found = 1;
        }
    }
    pthread_mutex_unlock(&film_open_lock);
    return found;
}

static struct film *film_from_handle(void *movie)
{
    return movie && film_replace_handle(movie, movie) ? movie : NULL;
}

/* Reports each failure once per film name and limits the total number of reports.
   The idle menu keeps trying to open the same film. */
static void film_report_once(const char *name, const char *why)
{
    static struct { uint32_t name; const char *why; } said[32];
    static unsigned count;
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    uint32_t hash = 2166136261u;
    const char *p;
    unsigned i;
    int fresh = 1;
    for (p = name; *p; ++p)
        hash = (hash ^ (uint8_t)*p) * 16777619u;
    pthread_mutex_lock(&lock);
    for (i = 0; i < count; ++i)
        if (said[i].name == hash && said[i].why == why)
            fresh = 0;
    if (fresh && count < sizeof(said) / sizeof(said[0])) {
        said[count].name = hash;
        said[count].why = why;
        ++count;
    } else {
        fresh = 0;
    }
    pthread_mutex_unlock(&lock);
    if (fresh)
        fprintf(stderr, "film: %s: %s\n", name, why);
}

/* Explains the loading screen and dark picture at startup if the first call reports a missing film
   or unavailable decoders. */
static void film_report_start(int missing)
{
    static int said;
    if (!__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED) && missing)
        fprintf(stderr,
                "film: with no film to show, each start has the game's loading screen for some seconds, and then "
                "a dark picture before the title: that is as it should be\n");
}

enum { film_alignment = 16 };

/* Allocates zeroed, aligned memory for the film player.
   The game may return an unaligned address, so *block keeps the original address for release. */
static void *film_allocate_aligned(size_t bytes, void **block)
{
    size_t allocation = bytes + film_alignment;
    if (allocation > 0x7fffffff)
        *block = NULL;
    else
        *block = film_allocator ? film_allocator((DWORD)allocation) : malloc(allocation);
    if (!*block)
        return NULL;
    memset(*block, 0, allocation);
    return (void *)(((uintptr_t)*block + film_alignment - 1) & ~(uintptr_t)(film_alignment - 1));
}

static double film_host_seconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec * 1e-9;
}

/* For an early close, record the last buttons the game saw.
   Limit reports because the menu plays its film repeatedly. */
static void film_report_early_close(const struct film *film)
{
    static unsigned said;
    char down[200] = "";
    int count = 0;
    if (film->ended || film->wrapped || __atomic_fetch_add(&said, 1, __ATOMIC_RELAXED) >= 20)
        return;
    if (film_has(port_gamepad_down))
        count = port_gamepad_down(down, sizeof(down));
    fprintf(stderr, "film: %s: the game closed it at picture %u of %u, %.1f s after it opened it; buttons down: %s\n",
            film->name, film->record.number, film->record.frames, film_host_seconds() - film->opened,
            count ? down : "none");
}

/* ---- Sound queue and device ---- */

/* Retires completed sound packets in order while the caller holds the lock.
   The device updates each status word when it plays or discards a packet. */
static void film_retire_slots(struct film *film)
{
    while (film->pending &&
           __atomic_load_n(&film->status[film->first], __ATOMIC_ACQUIRE) != XMEDIAPACKET_STATUS_PENDING) {
        film->played += film->slot_frames[film->first];
        film->first = (film->first + 1) % film_slots;
        --film->pending;
    }
}

/* Polling also advances devices without a sound thread. */
static void film_poll_stream(struct film *film)
{
    DWORD status;
    film_stream_call(film->stream, status)(film->stream, &status);
}

/* Return the slot after the pending packets while the caller holds the film lock. */
static inline __attribute__((always_inline)) unsigned film_next_slot(const struct film *film)
{
    return (film->first + film->pending) % film_slots;
}

/* Submits the samples in the current slot to the sound device.
   Returns 1 if the device accepts the packet. Failure ends the sound.
   Keep both PORT_STORE calls here so the app names film_sound_send
   if either address does not fit. */
static int film_sound_send(struct film *film)
{
    XMEDIAPACKET packet;
    unsigned slot;
    HRESULT result;
    memset(&packet, 0, sizeof(packet));
    pthread_mutex_lock(&film->lock);
    slot = film_next_slot(film);
    packet.pvBuffer = PORT_STORE(film->filling);
    packet.dwMaxSize = film->filled * film->channels * 2;
    packet.pdwStatus = PORT_STORE(&film->status[slot]);
    __atomic_store_n(&film->status[slot], XMEDIAPACKET_STATUS_PENDING, __ATOMIC_RELEASE);
    result = film_stream_call(film->stream, submit)(film->stream, &packet, NULL);
    if (result == S_OK) {
        film->slot_frames[slot] = film->filled;
        ++film->pending;
    }
    pthread_mutex_unlock(&film->lock);
    film->filling = NULL;
    film->filled = 0;
    return result == S_OK;
}

/* Returns the next free slot for the feeder to fill.
   If the queue is full, waits for the device to finish the oldest slot.
   Returns NULL if the film is closing. */
static int16_t *film_wait_for_slot(struct film *film)
{
    static const struct timespec moment = {0, film_slot_poll_ns};
    for (;;) {
        unsigned slot, pending;
        int stop;
        pthread_mutex_lock(&film->lock);
        film_retire_slots(film);
        stop = film->stop;
        pending = film->pending;
        slot = film_next_slot(film);
        pthread_mutex_unlock(&film->lock);
        if (stop)
            return NULL;
        if (pending < film_slots)
            return film->slots + (size_t)slot * film_slot_frames * film->channels;
        nanosleep(&moment, NULL);
        film_poll_stream(film);
    }
}

/* Copies decoded samples into the queue and submits each full slot.
   A packet can span several slots or fill only part of one.
   Returns 1 after taking all the samples. Returns 0 to stop decoding
   if the film closes while waiting for a slot or the device rejects a packet. */
static int film_queue_samples(void *context, const int16_t *samples, unsigned frames)
{
    struct film *film = context;
    while (frames) {
        unsigned count;
        if (!film->filling && (film->filling = film_wait_for_slot(film)) == NULL)
            return 0;
        count = film_slot_frames - film->filled < frames ? film_slot_frames - film->filled : frames;
        memcpy(film->filling + (size_t)film->filled * film->channels, samples,
               (size_t)count * film->channels * sizeof(*samples));
        film->filled += count;
        film->frames_received += count;
        samples += (size_t)count * film->channels;
        frames -= count;
        if (film->filled == film_slot_frames && !film_sound_send(film))
            return 0;
    }
    return 1;
}

/* Decodes a sound packet and queues its samples.
   Fills any shortfall with silence to keep later sound in sync.
   If the declared length exceeds two seconds of sound, uses the previous
   packet's length, or zero for the first packet.
   Returns 1 when the full length is queued, even if all of it is silence.
   Returns 0 when the feeder must stop. */
static int film_feed_packet(struct film *film, uint32_t bytes)
{
    enum { silence_frames = 256 };
    static const int16_t silence[silence_frames * 2];
    unsigned frames = film_word(film->sound_buffer) / (2 * film->channels);
    if (frames > 2 * film->file.track_rate)
        frames = film->packet_frames;
    film->packet_frames = frames;
    uint64_t end = film->frames_received + frames;
    if (!film_sound_decode(&film->sounds, film->sound_buffer, bytes, film->channels,
                           frames, film_queue_samples, film))
        return 0;
    while (film->frames_received < end) {
        uint64_t left = end - film->frames_received;
        if (!film_queue_samples(film, silence, left < silence_frames ? (unsigned)left : silence_frames))
            return 0;
    }
    return 1;
}

static void *film_feeder(void *given)
{
    struct film *film = given;
    uint32_t frame, bytes;
    int good = 1;
    if (film_has(port_host_fault_stack))
        port_host_fault_stack();
    for (frame = 0; good && frame < film->file.complete_frames; ++frame) {
        if (!film_file_sound(&film->file, frame, film->sound_buffer, &bytes))
            break;
        if (!bytes)
            continue;
        good = film_feed_packet(film, bytes);
        if (good) {
            pthread_mutex_lock(&film->lock);
            good = !film->stop;
            pthread_mutex_unlock(&film->lock);
        }
    }
    if (good && film->filling && film->filled)
        film_sound_send(film);
    pthread_mutex_lock(&film->lock);
    film->feeder_done = 1;
    pthread_mutex_unlock(&film->lock);
    return NULL;
}

/* Pauses the sound stream and starts the feeder thread to fill the queue.
   Playback can begin before the thread fills it. */
static void film_sound_start(struct film *film)
{
    if (!film->stream)
        return;
    film->stop = film->feeder_done = film->device_stalled = 0;
    film->first = film->pending = film->filled = 0;
    film->filling = NULL;
    film->played = film->last_played = film->frames_received = film->packet_frames = 0;
    IDirectSoundStream_Pause(film->stream, DSSTREAMPAUSE_PAUSE);
    film->feeder_started = pthread_create(&film->feeder, NULL, film_feeder, film) == 0;
    if (!film->feeder_started) {
        film->feeder_done = 1;
        film_report_once(film->name, "its sound has no thread to come from: the film is silent");
    }
#ifdef __linux__
    else
        pthread_setname_np(film->feeder, "film sound");
#endif
}

/* Join before discarding packets so the feeder cannot submit another. */
static void film_sound_stop(struct film *film)
{
    if (!film->stream)
        return;
    if (film->feeder_started) {
        pthread_mutex_lock(&film->lock);
        film->stop = 1;
        pthread_mutex_unlock(&film->lock);
        pthread_join(film->feeder, NULL);
        film->feeder_started = 0;
    }
    film_stream_call(film->stream, flush)(film->stream);
    film_library.flush(film->sounds.context);
}

/* Convert a fraction of 32768 to hundredths of a decibel below full volume. */
static LONG film_level(long volume)
{
    double level;
    if (volume <= 0)
        return -10000;
    if (volume >= 32768)
        return 0;
    level = 2000.0 * log10((double)volume / 32768.0);
    return level < -10000.0 ? -10000 : (LONG)(level - 0.5);
}

void *__stdcall bink_on_direct_sound_open(void *device)
    __asm__("?bink_on_direct_sound_open@@Y" PORT_CC("G") "PAXPAX@Z");

/* Send the selected speakers to the stream. Keep PORT_STORE in each caller so the app
   names that caller if the address does not fit. */
static void film_apply_outputs(struct film *film, PORT_ADDRESS(DSMIXBINVOLUMEPAIR *) pairs)
{
    DSMIXBINS outputs = {film->output_count, pairs};
    IDirectSoundStream_SetMixBins(film->stream, &outputs);
}

/* Opens the first track's decoder and sound stream and adds the space
   for the sound queue to *buffer_bytes.
   If either fails to open, the film plays without sound and the queue
   takes no space. */
static void film_sound_make(struct film *film, size_t *buffer_bytes)
{
    WAVEFORMATEX format;
    DSSTREAMDESC description;
#ifdef __aarch64__
    DWORD stream = 0;
#endif
    const char *why = NULL;
    /* Without an output the mixer counts time asleep. Keep the pictures
       on the film's clock alone. */
    if (film_has(sound_output_active) && !sound_output_active())
        return;
    film->channels = film->file.track_flags & film_track_stereo ? 2 : 1;
#ifdef __APPLE__
    /* On the Mac the game passes the address of a stub for bink_on_direct_sound_open.
       It registers no other opener, so a non-NULL address is enough. */
    if (!film->file.tracks || !film_sound_device || !film_sound_opener ||
#else
    if (!film->file.tracks || !film_sound_device || film_sound_opener != (void *)bink_on_direct_sound_open ||
#endif
        !film_has(IDirectSound_CreateSoundStream) || !film_has(IDirectSoundStream_Pause) ||
        !film_has(IDirectSoundStream_SetMixBins) || !film_has(IDirectSoundStream_SetMixBinVolumes))
        return; /* a film without sound, or a game without a sound device */
    memset(&format, 0, sizeof(format));
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = (WORD)film->channels;
    format.nSamplesPerSec = film->file.track_rate;
    format.nBlockAlign = (WORD)(film->channels * 2);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    format.wBitsPerSample = 16;
    memset(&description, 0, sizeof(description));
    description.dwMaxAttachedPackets = film_slots;
    description.lpwfxFormat = PORT_STORE(&format);
    if (!film_sound_open(&film->sounds, film->file.tag, film->file.track_rate, film->channels,
                         film->file.track_flags & film_track_cosine))
        why = "the decoder does not take its sound: the film is silent";
#ifdef __aarch64__
    else if (IDirectSound_CreateSoundStream((LPDIRECTSOUND)film_sound_device, &description, &stream, NULL) != S_OK ||
             !stream)
#else
    else if (IDirectSound_CreateSoundStream((LPDIRECTSOUND)film_sound_device, &description,
                                             &film->stream, NULL) != S_OK ||
             !film->stream)
#endif
        why = "the sound device does not take its sound: the film is silent";
    if (why) {
        film->stream = NULL;
        film_decoder_close(&film->sounds);
        film_report_once(film->name, why);
        return;
    }
#ifdef __aarch64__
    film->stream = PORT_LOAD(LPDIRECTSOUNDSTREAM, stream);
#endif
    /* the two front speakers at full level until the game says otherwise */
    film->outputs[0].dwMixBin = 0;
    film->outputs[1].dwMixBin = 1;
    film->output_count = 2;
    film_apply_outputs(film, PORT_STORE(film->outputs));
    *buffer_bytes += (size_t)film_slots * film_slot_frames * film->channels * sizeof(int16_t);
}

/* ---- Picture clock ---- */

/* Starts sound and picture time together at the first wait.
   If the caller skips the wait, decoding the second picture starts both. */
static void film_start(struct film *film)
{
    film->running = 1;
    film->mix_time = film->heard = 0;
    film->last_update = film_host_seconds();
    film->waited = 0;
    if (film->stream)
        IDirectSoundStream_Pause(film->stream, DSSTREAMPAUSE_RESUME);
}

/* Keeps the clock between completed sound and one slot plus FILM_CLOCK_SLACK ahead of it.
   The upper limit goes away when the feeder finishes and the queue empties, or when the device stalls.
   Each poll counts only a limited time toward a stall so a long host pause cannot trigger one by itself. */
static double film_follow_sound(struct film *film, double step, double time)
{
    uint64_t played;
    unsigned pending;
    int feeder_done;
    film_poll_stream(film);
    pthread_mutex_lock(&film->lock);
    film_retire_slots(film);
    played = film->played;
    pending = film->pending;
    feeder_done = film->feeder_done;
    pthread_mutex_unlock(&film->lock);
    double low = (double)played / film->file.track_rate;
    if (time < low)
        time = low;
    if (pending || !feeder_done) {
        double high = low + (double)film_slot_frames / film->file.track_rate + FILM_CLOCK_SLACK;
        if (time > high)
            time = high;
        if (played != film->last_played || !pending) {
            film->last_played = played;
            film->waited = 0;
        } else if ((film->waited += fmin(step, FILM_MAX_STALL_SECONDS_PER_POLL)) > FILM_DEVICE_PATIENCE) {
            film->device_stalled = 1;
            film_report_once(film->name, "the sound device takes none of its sound: the film goes on by the clock");
        }
    }
    return time;
}

/* Returns the picture clock in seconds since playback starts.
   The mixer runs ahead of the speakers, so subtract the queued output.
   Never move the picture clock backward if that delay increases. */
static double film_now(struct film *film)
{
    double host, step, time;
    if (!film->running)
        return film->heard;
    host = film_host_seconds();
    step = host - film->last_update;
    if (step > FILM_ASLEEP)
        step = 0;
    time = film->mix_time + step;
    if (film->stream && !film->device_stalled)
        time = film_follow_sound(film, step, time);
    film->mix_time = time;
    film->last_update = host;
    if (film->stream && !film->device_stalled && film_has(sound_output_behind))
        time -= (double)sound_output_behind() / sound_output_rate;
    if (film->heard < time)
        film->heard = time;
    return film->heard;
}

/* ---- Pictures ---- */

static int film_decode_next(struct film *film)
{
    struct film_parts parts;
    if (film_file_frame(&film->file, film->decoded, film->picture_buffer, &parts) &&
        film_picture_decode(&film->pictures, parts.picture, parts.picture_bytes, film->record.width,
                            film->record.height, &film->picture)) {
        film->have_picture = 1;
        ++film->decoded;
        return 1;
    }
    /* The decoder may already have released the previous picture. */
    film->have_picture = 0;
    film->ended = 1;
    film_report_once(film->name, film->decoded >= film->file.complete_frames
        ? "the file is cut off: the film ends early. Copy the bink folder of your copy of the game again"
        : "the file is damaged: the film ends early. Copy the bink folder of your copy of the game again");
    return 0;
}

/* Scale the YUV contributions by 256 so conversion needs only adds
   and a shift per pixel. Only revision k uses the full luma range. */
static void film_colours(struct film *film, int full_range)
{
    int i;
    for (i = 0; i < 256; ++i) {
        if (full_range) {
            film->luma[i] = 256 * i + 128;
            film->red[i] = 359 * (i - 128);
            film->green_u[i] = -88 * (i - 128);
            film->green_v[i] = -183 * (i - 128);
            film->blue[i] = 454 * (i - 128);
        } else {
            film->luma[i] = 298 * (i - 16) + 128;
            film->red[i] = 409 * (i - 128);
            film->green_u[i] = -100 * (i - 128);
            film->green_v[i] = -208 * (i - 128);
            film->blue[i] = 516 * (i - 128);
        }
    }
}

static uint8_t film_byte(int value)
{
    return value < 0 ? 0 : value > 0xffff ? 255 : (uint8_t)(value >> 8);
}

/* Resets the decoders, picture count and clock and restarts the sound feeder.
   This happens only when the game asks for another picture after it
   advances past the last one. */
static void film_rewind(struct film *film)
{
    film_sound_stop(film);
    film_library.flush(film->pictures.context);
    film->decoded = film->skipped = 0;
    film->wrapped = film->running = 0;
    film->mix_time = film->heard = 0;
    film_sound_start(film);
}

/* Stops the sound and releases the stream, decoders, files, lock and film memory.
   It also handles a partially opened film. */
static void film_end(struct film *film)
{
    film_sound_stop(film);
    if (film->stream)
        film_stream_call(film->stream, release)(film->stream);
    film_decoder_close(&film->sounds);
    film_decoder_close(&film->pictures);
    film_file_close(&film->file);
    if (film->lock_ready)
        pthread_mutex_destroy(&film->lock);
    if (film->from_game) {
        void (__stdcall *release)(void *) = film->release;
        void *buffers = film->buffers_block, *block = film->block;
#ifdef PORT_APP
		PORT_APP_WORD(buffers);
		PORT_APP_WORD(block);
#endif
        if (release && buffers)
            release(buffers);
        if (release)
            release(block);
    } else {
        free(film->buffers_block);
        free(film->block);
    }
}

/* ---- Game entry points ---- */

/* Register the game's memory callbacks for films opened from now on.
   The player uses them for the record, index, packet buffers and sound slots.
   The decoder libraries allocate their own private data. Return 0 on success. */
int __stdcall BinkSetMemory(film_allocate allocate, film_release release)
    __asm__("?BinkSetMemory@@Y" PORT_CC("G") "HP6" PORT_CC("G") "PAXK@ZP6" PORT_CC("G") "XPAX@Z@Z");
int __stdcall BinkSetMemory(film_allocate allocate, film_release release)
{
    film_allocator = allocate;
    film_releaser = release;
    return 0;
}

/* Save the device and the function address that identifies its sound system. */
void __stdcall bink_register_sound_opener(void *open, void *device)
    __asm__("?bink_register_sound_opener@@Y" PORT_CC("G") "XPAX0@Z");
void __stdcall bink_register_sound_opener(void *open, void *device)
{
    film_sound_opener = open;
    film_sound_device = device;
}

/* The game passes this address to select the sound device.
   film_sound_make opens the stream when the film opens. */
void *__stdcall bink_on_direct_sound_open(void *device)
{
    (void)device;
    return NULL;
}

/* Reads the frame index and sets up the decoders, buffers and picture timing for playback.
   The index follows struct film. A second allocation holds both packet buffers and the sound queue, if any.
   Returns NULL on success or a message explaining why the film cannot open. */
static const char *film_prepare(struct film *film)
{
    const struct film_file *file = &film->file;
    const char *why;
    size_t buffer_bytes, packet_bytes;
    film->lock_ready = pthread_mutex_init(&film->lock, NULL) == 0;
    if (!film->lock_ready)
        return "the host has no lock for it";
    if (!film_file_read_index(&film->file, (uint32_t *)(film + 1), &why))
        return why;
    if (!film_picture_open(&film->pictures, file->tag, file->picture_flags, file->width, file->height))
        return "the decoder does not take it";
    /* Give each thread a padded, aligned buffer for the largest frame. */
    packet_bytes = ((size_t)file->largest + library_padding + film_alignment - 1) & ~(size_t)(film_alignment - 1);
    buffer_bytes = 2 * packet_bytes;
    film_sound_make(film, &buffer_bytes);
    film->picture_buffer = film_allocate_aligned(buffer_bytes, &film->buffers_block);
    if (!film->picture_buffer)
        return "the game has no memory for it";
    film->sound_buffer = film->picture_buffer + packet_bytes;
    film->slots = (int16_t *)(film->sound_buffer + packet_bytes);
    film->record.width = file->width;
    film->record.height = file->height;
    film->record.frames = file->frames;
    film->record.number = 1;
    film->record.rate = file->rate;
    film->record.rate_divisor = file->rate_divisor;
    film->period = (double)file->rate_divisor / (double)file->rate;
    film_colours(film, (file->tag >> 24) == 'k');
    return NULL;
}

/* Opens a film for playback and returns its handle, or NULL on failure.
   A successful open clears queued gamepad presses and starts filling the
   sound queue if there is a stream. The stream stays paused until film_start. */
void *__stdcall bink_open_movie(const char *name, DWORD flags)
    __asm__("?bink_open_movie@@Y" PORT_CC("G") "PAXPBDK@Z");
void *__stdcall bink_open_movie(const char *name, DWORD flags)
{
    struct film_file file;
    struct film *film;
    const char *why;
    void *block;
    (void)flags; /* Disc read flags do not apply to host files. */
    if (!name)
        return NULL;
    if (!film_file_open(&file, name, &why)) {
        film_report_once(name, why);
        if (!strcmp(why, "the file is not there"))
            film_report_start(1);
        return NULL;
    }
    if ((why = film_library_ready()) != NULL) {
        film_file_close(&file);
        film_report_once("the game's films are skipped", why);
        film_report_start(1);
        return NULL;
    }
    film = film_allocate_aligned(sizeof(*film) + film_file_index_bytes(&file), &block);
    if (!film) {
        film_file_close(&file);
        film_report_once(name, "the game has no memory for it");
        return NULL;
    }
    film->block = block;
    film->from_game = film_allocator != NULL;
    film->release = film_releaser;
    film->file = file;
    snprintf(film->name, sizeof(film->name), "%s", name);
    why = film_prepare(film);
    if (why)
        goto bad;
    why = "too many films are open";
    if (!film_replace_handle(NULL, film))
        goto bad;
    film->opened = film_host_seconds();
    film_report_start(0);
    if (film_has(port_gamepad_film))
        port_gamepad_film(1);
    film_sound_start(film);
    return film;
bad:
    film_report_once(name, why);
    film_end(film);
    return NULL;
}

/* Selects up to eight outputs for the first sound track, each at full volume.
   Only the first track plays. Returns 1 if the request goes to the device,
   even if the device rejects it. Returns 0 otherwise. */
int __stdcall bink_track_set_mix_bins(void *movie, DWORD track, DWORD *bins, DWORD count)
    __asm__("?bink_track_set_mix_bins@@Y" PORT_CC("G") "HPAXKPAKK@Z");
int __stdcall bink_track_set_mix_bins(void *movie, DWORD track, DWORD *bins, DWORD count)
{
    struct film *film = film_from_handle(movie);
    DWORD i;
    if (!film || track || !bins || !film->stream)
        return 0;
    if (count > sizeof(film->outputs) / sizeof(film->outputs[0]))
        count = sizeof(film->outputs) / sizeof(film->outputs[0]);
    for (i = 0; i < count; ++i) {
        film->outputs[i].dwMixBin = bins[i];
        film->outputs[i].lVolume = 0;
    }
    film->output_count = (unsigned)count;
    film_apply_outputs(film, PORT_STORE(film->outputs));
    return 1;
}

/* Sets the volume of each named output that the first track already uses.
   Returns 1 if the request goes to the device, even if no names match
   or the device rejects it. Returns 0 otherwise. */
int __stdcall bink_track_set_bin_volumes(void *movie, DWORD track, DWORD *bins, LONG *volumes, DWORD count)
    __asm__("?bink_track_set_bin_volumes@@Y" PORT_CC("G") "HPAXKPAKPAJK@Z");
int __stdcall bink_track_set_bin_volumes(void *movie, DWORD track, DWORD *bins, LONG *volumes, DWORD count)
{
    struct film *film = film_from_handle(movie);
    DWORD i;
    unsigned j;
    if (!film || track || !bins || !volumes || !film->stream)
        return 0;
    for (i = 0; i < count; ++i)
        for (j = 0; j < film->output_count; ++j)
            if (film->outputs[j].dwMixBin == bins[i])
                film->outputs[j].lVolume = film_level(volumes[i]);
    DSMIXBINS outputs = {film->output_count, PORT_STORE(film->outputs)};
    IDirectSoundStream_SetMixBinVolumes(film->stream, &outputs);
    return 1;
}

/* Returns 1 while the game must wait for the next picture.
   Returns 0 when the picture is due, the handle is invalid, the film ends
   or the picture number wraps to 1.
   The first wait starts sound and picture time. Picture N is due after N - 1 periods.
   Sleep between polls unless the deadline is close. */
int __stdcall bink_is_frame_pending(void *movie) __asm__("?bink_is_frame_pending@@Y" PORT_CC("G") "HPAX@Z");
int __stdcall bink_is_frame_pending(void *movie)
{
    static const struct timespec moment = {0, film_picture_poll_ns};
    struct film *film = film_from_handle(movie);
    double left;
    if (!film || film->ended || film->wrapped)
        return 0;
    if (!film->running)
        film_start(film);
    left = (double)(film->record.number - 1) * film->period - film_now(film);
    if (left <= 0)
        return 0;
    if (left > FILM_SLEEP_THRESHOLD_SECONDS)
        nanosleep(&moment, NULL);
    return 1;
}

/* Decode through the target picture and leave it ready for bink_copy_decoded_frame.
   Decode intervening pictures without showing them.
   Stop catch-up one picture short of the end so the next advance sets
   the number to the last picture, which the game tests for.
   Return 1 if decoding succeeds and skips showing at least one picture.
   Return 0 otherwise, including when decoding fails. */
int __stdcall bink_decode_current_frame(void *movie) __asm__("?bink_decode_current_frame@@Y" PORT_CC("G") "HPAX@Z");
int __stdcall bink_decode_current_frame(void *movie)
{
    struct film *film = film_from_handle(movie);
    uint32_t number, target;
    if (!film || film->ended)
        return 0;
    if (film->wrapped)
        film_rewind(film);
    number = target = film->record.number;
    if (film->running && number < film->record.frames) {
        double pictures = film_now(film) / film->period;
        uint32_t most = film->record.frames - 1, due;
        if (most - number > film_skip_limit)
            most = number + film_skip_limit;
        due = pictures >= (double)most ? most : (uint32_t)pictures + 1;
        if (due > number)
            target = due;
    } else if (!film->running && number > 1) {
        film_start(film); /* a caller that never waits still hears the film */
    }
    while (film->decoded < target)
        if (!film_decode_next(film))
            return 0;
    film->skipped = target - number;
    film->record.last_number = target;
    return film->skipped != 0;
}

/* Wrap the counter now but rewind only if the game asks for another
   picture. Report a truncated film as being at its last picture. */
void __stdcall bink_advance_movie_frame(void *movie) __asm__("?bink_advance_movie_frame@@Y" PORT_CC("G") "XPAX@Z");
void __stdcall bink_advance_movie_frame(void *movie)
{
    struct film *film = film_from_handle(movie);
    if (!film)
        return;
    if (film->ended) {
        film->record.number = film->record.frames;
    } else if (film->record.number >= film->record.frames) {
        film->record.number = 1;
        film->wrapped = 1;
        film->running = 0;
        film->mix_time = film->heard = 0;
    } else {
        film->record.number += 1 + film->skipped;
    }
    film->skipped = 0;
}

/* Copies the decoded picture to the destination as 32-bit pixels,
   with blue, green, red and 255 in that order.
   Clips the picture to the destination rows and pitch.
   If decoding fails, leaves the last picture on screen or fills with
   black if no picture has been copied.
   Returns 1 for a decoded picture even if entirely clipped, 0 otherwise. */
int __stdcall bink_copy_decoded_frame(void *movie, void *destination, LONG pitch, LONG height,
                                        LONG x, LONG y, DWORD flags)
    __asm__("?bink_copy_decoded_frame@@Y" PORT_CC("G") "HPAX0JJJJK@Z");
int __stdcall bink_copy_decoded_frame(void *movie, void *destination, LONG pitch, LONG height,
                                        LONG x, LONG y, DWORD flags)
{
    struct film *film = film_from_handle(movie);
    long row, first, last, fit;
    if (!film || !destination || (flags & 0xf) != film_surface_32 || (film->copied && !film->have_picture))
        return 0;
    fit = (pitch < 0 ? -pitch : pitch) / 4;
    first = x < 0 ? -x : 0;
    last = fit - x < (long)film->record.width ? fit - x : (long)film->record.width;
    for (row = 0; row < (long)film->record.height && y + row < height; ++row) {
        uint8_t *out = (uint8_t *)destination + (ptrdiff_t)(y + row) * pitch + (ptrdiff_t)(x + first) * 4;
        long column;
        if (y + row < 0)
            continue;
        if (!film->have_picture) {
            for (column = first; column < last; ++column, out += 4) {
                out[0] = out[1] = out[2] = 0;
                out[3] = 255;
            }
        } else {
            const uint8_t *luma = film->picture.plane[0] + (ptrdiff_t)row * film->picture.row[0];
            const uint8_t *u = film->picture.plane[1] + (ptrdiff_t)(row / 2) * film->picture.row[1];
            const uint8_t *v = film->picture.plane[2] + (ptrdiff_t)(row / 2) * film->picture.row[2];
            for (column = first; column < last; ++column, out += 4) {
                int light = film->luma[luma[column]], cu = u[column / 2], cv = v[column / 2];
                out[0] = film_byte(light + film->blue[cu]);
                out[1] = film_byte(light + film->green_u[cu] + film->green_v[cv]);
                out[2] = film_byte(light + film->red[cv]);
                out[3] = 255;
            }
        }
    }
    film->copied = 1;
    return film->have_picture;
}

void __stdcall bink_close_decoder(void *movie) __asm__("?bink_close_decoder@@Y" PORT_CC("G") "XPAX@Z");
void __stdcall bink_close_decoder(void *movie)
{
    if (movie && film_replace_handle(movie, NULL)) {
        film_report_early_close(movie);
        if (film_has(port_gamepad_film))
            port_gamepad_film(0);
        film_end(movie);
    }
}
