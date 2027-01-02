/* Plays the game's films and copies their pictures to textures.
   Start at bink_open_movie. For each picture the game calls bink_decode_current_frame
   and bink_advance_movie_frame, in that order. It then calls bink_copy_decoded_frame
   if locking the texture gives it a pixel address.
   It polls bink_is_frame_pending before the next picture.
   film_file.h reads the film file and movie_decoder.h decodes its packets.
   A feeder thread queues sound. The game thread times the pictures by
   the sound the player hears, or by the host clock for a silent film.
   If a read fails while the disk of the game's copies is away, the film
   can stand still until the disk is back or the game closes it (film_stands).
   If only the film's disk stays away, the film ends early. */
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
#include "../runtime/host_waits.h"
#include "../sound/output.h"
#include "../runtime/host_input.h"
#include "film_file.h"
#include "movie_decoder.h"
#include "film_report.h"

#define FILM_DEVICE_CALL(name, bytes) extern __typeof__(name) name PORT_SYMBOL(name, "_" #name "@" #bytes) FILM_OPTIONAL
FILM_DEVICE_CALL(IDirectSound_CreateSoundStream, 16);
FILM_DEVICE_CALL(IDirectSoundStream_SetHeadroom, 8);
FILM_DEVICE_CALL(IDirectSoundStream_Pause, 8);
FILM_DEVICE_CALL(IDirectSoundStream_SetMixBins, 8);
FILM_DEVICE_CALL(IDirectSoundStream_SetMixBinVolumes, 8);
extern __typeof__(port_host_fault_stack) port_host_fault_stack FILM_OPTIONAL;
extern __typeof__(port_host_disc_wait) port_host_disc_wait FILM_OPTIONAL;
extern __typeof__(port_host_disc_wait_left) port_host_disc_wait_left FILM_OPTIONAL;
extern __typeof__(sound_output_active) sound_output_active FILM_OPTIONAL;
extern __typeof__(sound_output_behind) sound_output_behind FILM_OPTIONAL;
extern __typeof__(port_gamepad_film) port_gamepad_film FILM_OPTIONAL;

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
/* Treat a longer gap between looks as sleep or a pause in the program.
   With its clock thread running, the mixer leaves such a time out too (port/sound/mixer.c). */
#define FILM_ASLEEP 2.0
/* The low flag bits select 32-bit pixels, blue first. */
enum { film_surface_32 = 3 };

struct film {
    struct film_record record; /* first: the game reads it at the handle */
    void *block, *buffers_block; /* original addresses before alignment */
    void (__stdcall *release)(void *);
    int from_game, lock_ready;
    char name[260]; /* the game's own for it, by which the file is opened again */
    struct film_file file;
    struct film_decoder pictures, sounds;
    struct film_picture picture; /* the last one decoded */
    uint8_t *picture_buffer, *sound_buffer;
    uint32_t decoded;            /* the pictures decoded so far */
    uint32_t skipped;            /* pictures skipped by decoding, cleared on advance */
    int have_picture, copied, ended, wrapped;
    int luma[256], red[256], green_u[256], green_v[256], blue[256];

    /* Seconds on the game thread. Only the host timestamps are absolute. */
    int running, device_stalled;
    double mix_time, heard, last_update, period, opened;
    double behind;               /* how much later than the mixer the speakers play */
    double waited;               /* for the sound device to finish a packet */
    uint64_t last_played;

    /* The game thread's wait for a disk that is away. */
    struct port_disk_wait disk;
    int stands;                  /* the picture and the sound stand still meanwhile */
    int disk_error;              /* the last failure's, by errno's number */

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
    unsigned sound_file_generation; /* picture_file_generation at the last open attempt */
    pthread_mutex_t lock;    /* guards what follows, between the two threads */
    int stop, feeder_done;
    int feeder_asks, feeder_error; /* its read has failed: it waits for the game thread, which looks for the disk */
    unsigned picture_file_generation; /* how often the game thread has opened the file anew */
    int unreadable;          /* the file is given up */
    unsigned first, pending; /* the oldest slot the device has, and how many */
    uint64_t played;         /* the frames of the slots the device has finished */
};

/* ---- Registration and open handles ---- */

typedef void *(__stdcall *film_allocate)(DWORD);
typedef void (__stdcall *film_release)(void *);
static film_allocate film_allocator;
static film_release film_releaser;
static void *film_sound_opener, *film_sound_device;

/* Only dereference handles in this table. The game asks to close any non-null handle it holds.
   Closing a film removes its handle. */
enum { film_handle_limit = 4 };
static struct film *film_open[film_handle_limit];
static pthread_mutex_t film_open_lock = PTHREAD_MUTEX_INITIALIZER;

/* Puts film into the first slot of film_open whose handle equals before.
   Takes film_open_lock itself. Only the last close ends film input.
   Return 1 if a slot matches and 0 otherwise. NULL denotes a free slot.
   Pass the same non-null handle twice to test whether it is open. */
static int film_replace_handle(struct film *before, struct film *film)
{
    unsigned i;
    int found = 0, last = 0;
    pthread_mutex_lock(&film_open_lock);
    for (i = 0; i < film_handle_limit && !found; ++i) {
        if (film_open[i] == before) {
            film_open[i] = film;
            found = 1;
        }
    }
    if (found && !film) {
        for (i = 0; i < film_handle_limit && !film_open[i]; ++i)
            ;
        last = i == film_handle_limit;
    }
    pthread_mutex_unlock(&film_open_lock);
    if (last && film_has(port_gamepad_film))
        port_gamepad_film(0);
    return found;
}

static struct film *film_from_handle(void *movie)
{
    return movie && film_replace_handle(movie, movie) ? movie : NULL;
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

/* Reports how far the game played the film, as it closes it. */
static void film_report_close(struct film *film)
{
    double seconds = film_host_seconds() - film->opened, sound = -1;
    if (film->stream) {
        pthread_mutex_lock(&film->lock);
        sound = (double)film->played / film->file.track_rate;
        pthread_mutex_unlock(&film->lock);
    }
    if (!film->ended && !film->wrapped)
        film_report_early_close(film->name, film->record.number, film->record.frames, seconds);
    film_note_closed(film->name, film->wrapped ? film->record.frames : film->record.number, seconds, sound);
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

/* Asks the stream for its status and drops the answer.
   The call also advances the mixer if a packet or flush may have ended.
   This lets devices without a sound thread make progress. */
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

/* The app can end the thread here. Hold no film or device lock. */
static void film_wait_for_resume(void)
{
#ifdef PORT_APP
    port_app_wait();
#endif
}

/* Returns the next free slot for the feeder to fill.
   If the queue is full, waits for the device to finish the oldest slot.
   Returns NULL if the film is closing. */
static int16_t *film_wait_for_slot(struct film *film)
{
    static const struct timespec moment = {0, film_slot_poll_ns};
    film_wait_for_resume();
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
        film_wait_for_resume();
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

/* Leaves the search for the disk to the game thread, after a read of the feeder's failed with this error. Returns 1 when
   the game thread has opened the file anew, and 0 if the film closes or its file is given up. */
static int film_feeder_waits(struct film *film, int error)
{
    static const struct timespec moment = {0, film_slot_poll_ns};
    int asks, given_up;
    pthread_mutex_lock(&film->lock);
    film->feeder_error = error;
    film->feeder_asks = film->picture_file_generation == film->sound_file_generation;
    pthread_mutex_unlock(&film->lock);
    do {
        nanosleep(&moment, NULL);
        film_wait_for_resume();
        pthread_mutex_lock(&film->lock);
        asks = film->feeder_asks;
        given_up = film->stop || film->unreadable;
        pthread_mutex_unlock(&film->lock);
    } while (asks && !given_up);
    return !given_up;
}

static int film_stopping(struct film *film)
{
    pthread_mutex_lock(&film->lock);
    int stop = film->stop;
    pthread_mutex_unlock(&film->lock);
    return stop;
}

/* Reads the first sound track's packet for this frame into sound_buffer.
   Returns 1 with the packet length in *bytes. A packet too short to hold
   its decoded size gives zero bytes. Returns 0 if the feeder must stop.
   If the disk goes away, waits for the game thread to reopen the file
   before reopening it for sound. */
static int film_feeder_read(struct film *film, uint32_t frame, uint32_t *bytes)
{
    do {
        int good = 1;
        unsigned opened;
        pthread_mutex_lock(&film->lock);
        opened = film->picture_file_generation;
        int stop = film->stop;
        pthread_mutex_unlock(&film->lock);
        if (stop)
            return 0;
        if (film->sound_file_generation != opened) {
            film->sound_file_generation = opened;
            good = film_file_again(film->name, &film->file.sounds);
            if (film_stopping(film))
                return 0;
        }
        if (good && film_file_sound_size(&film->file, frame, bytes)) {
            if (!*bytes)
                return 1;
            /* A skip during the length read must not start a second read. */
            if (film_stopping(film))
                return 0;
            if (film_read(&film->file.sounds, film->file.index[frame] + 4, film->sound_buffer, *bytes))
                return 1;
        }
    } while (errno && !film_stopping(film) && film_feeder_waits(film, errno));
    return 0;
}

static void *film_feeder(void *given)
{
    struct film *film = given;
    uint32_t frame, bytes;
    int good = 1;
    if (film_has(port_host_fault_stack))
        port_host_fault_stack();
    for (frame = 0; good && frame < film->file.complete_frames; ++frame) {
        film_wait_for_resume();
        if (!film_feeder_read(film, frame, &bytes))
            break;
        if (!bytes)
            continue;
        film_wait_for_resume();
        good = film_feed_packet(film, bytes);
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
    film->stop = film->feeder_done = film->feeder_asks = film->device_stalled = 0;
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

/* Ends the feeder thread, discards the queued packets and resets the sound decoder.
   Silence the stream before joining, since the feeder may be in a disk read.
   Join before discarding packets so the feeder cannot submit another. */
static void film_sound_stop(struct film *film)
{
    if (!film->stream)
        return;
    if (film->feeder_started) {
        pthread_mutex_lock(&film->lock);
        film->stop = 1;
        int pause = film->running && (!film->feeder_done || film->pending);
        pthread_mutex_unlock(&film->lock);
        if (pause)
            IDirectSoundStream_Pause(film->stream, DSSTREAMPAUSE_PAUSE);
        pthread_join(film->feeder, NULL);
        film->feeder_started = 0;
    }
    film_stream_call(film->stream, flush)(film->stream);
    film_library.flush(film->sounds.context);
}

/* The console's film volume curve is 33.3 dB per factor of ten.
   The device takes hundredths of a decibel, with -10000 for silence. */
static LONG film_level(long volume)
{
    double level;
    if (volume <= 0)
        return -10000;
    if (volume >= 32767)
        return 0;
    level = 3330.0 * log10((double)volume / 32767.0);
    return level < -10000.0 ? -10000 : (LONG)(level - 0.5);
}

/* Send the selected speakers to the stream. Keep PORT_STORE in each caller so the app
   names that caller if the address does not fit. */
static void film_apply_outputs(struct film *film, PORT_ADDRESS(DSMIXBINVOLUMEPAIR *) pairs)
{
    DSMIXBINS outputs = {film->output_count, pairs};
    IDirectSoundStream_SetMixBins(film->stream, &outputs);
}

/* Returns 1 if the player can try to open the film's sound. That takes a track, a device and
   an opener from the game, and the stream calls. If present, sound_output_active must return true.
   The app's report says why a film with a track is silent.
   The game has one opener, bink_on_direct_sound_open. In an app and on the Mac it gives the address of a function
   in front of that one, so any address stands for the game's sound. */
static int film_may_sound(const struct film *film)
{
    if (!film->file.tracks)
        return 0;
    /* Without an output, keep the pictures on the film's clock alone.
       The mixer can count time asleep when its clock thread is off. */
    if (film_has(sound_output_active) && !sound_output_active()) {
        film_note(film->name, "the game's sound goes nowhere: the film is silent");
        return 0;
    }
    if (film_sound_device && film_sound_opener &&
        film_has(IDirectSound_CreateSoundStream) && film_has(IDirectSoundStream_SetHeadroom) &&
        film_has(IDirectSoundStream_Pause) &&
        film_has(IDirectSoundStream_SetMixBins) && film_has(IDirectSoundStream_SetMixBinVolumes))
        return 1;
    film_report_once(film->name, "the game has no sound device for it: the film is silent");
    return 0;
}

/* Makes the stream for the film's sound, which film_sound_start pauses. Returns 1 if the device gives one. */
static int film_stream_make(struct film *film)
{
    WAVEFORMATEX format;
    DSSTREAMDESC description;
    PORT_ADDRESS(LPDIRECTSOUNDSTREAM) stream = 0;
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
    if (IDirectSound_CreateSoundStream((LPDIRECTSOUND)film_sound_device, &description, &stream, NULL) != S_OK)
        return 0;
    film->stream = PORT_LOAD(LPDIRECTSOUNDSTREAM, stream);
    if (!film->stream)
        return 0;
    /* The device starts a stream 6 dB down. The console's film library takes that back, too. */
    IDirectSoundStream_SetHeadroom(film->stream, 0);
    return 1;
}

/* Opens the first track's decoder and sound stream and adds the space
   for the sound queue to *buffer_bytes.
   If either fails to open, the film plays without sound and the queue
   takes no space. */
static void film_sound_make(struct film *film, size_t *buffer_bytes)
{
    const char *why = NULL;
    if (!film_may_sound(film))
        return;
    film->channels = film->file.track_flags & film_track_stereo ? 2 : 1;
    if (!film_sound_open(&film->sounds, film->file.tag, film->file.track_rate, film->channels,
                         film->file.track_flags & film_track_cosine))
        why = "the decoder does not take its sound: the film is silent";
    else if (!film_stream_make(film))
        why = "the sound device does not take its sound: the film is silent";
    if (why) {
        film_decoder_close(&film->sounds);
        film_report_once(film->name, why);
        return;
    }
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
    double packet = (double)film_slot_frames / film->file.track_rate;
    if (played != film->last_played) {
        /* On the first packet after a gap, discard the clock's lead. */
        if (film->waited > packet)
            time = low;
        film->last_played = played;
        film->waited = 0;
        film->device_stalled = 0;
    } else if (film->device_stalled) {
        return time;
    } else if (pending || !feeder_done) {
        film->waited += fmin(step, FILM_MAX_STALL_SECONDS_PER_POLL);
        if (film->waited > FILM_DEVICE_PATIENCE) {
            film->device_stalled = 1;
            film_report_once(film->name, pending
                ? "the sound device takes none of its sound: the film goes on by the clock"
                : "the sound thread is late: the film goes on by the clock");
        }
    }
    if (time < low)
        time = low;
    if (!pending && !feeder_done)
        return low; /* Nothing playing to interpolate between polls. */
    if (pending) {
        double high = low + packet + FILM_CLOCK_SLACK;
        if (time > high)
            time = high;
    }
    return time;
}

/* Updates the picture clock in seconds since playback starts.
   Returns 1 if sound held the picture clock still while the host clock advanced.
   The mixer runs ahead of the speakers, so subtract the queued output.
   While the device is stalled its last delay stands, or the pictures would jump.
   Never move the picture clock backward if that delay increases. */
static int film_update_clock(struct film *film)
{
    double host, step, time;
    if (!film->running)
        return 0;
    host = film_host_seconds();
    step = host - film->last_update;
    if (step > FILM_ASLEEP)
        step = 0;
    time = film->mix_time + step;
    if (film->stream)
        time = film_follow_sound(film, step, time);
    film->mix_time = time;
    film->last_update = host;
    if (film->stream && !film->device_stalled && film_has(sound_output_behind))
        film->behind = (double)sound_output_behind() / sound_output_rate;
    time -= film->behind;
    if (time <= film->heard)
        return film->stream && step > 0;
    film->heard = time;
    return 0;
}

/* The clock can run a little ahead of the device. Before closing or rewinding,
   let it finish packets that fit within the film, even a short last packet. */
static int film_last_sound_pending(struct film *film)
{
    if (!film->wrapped || !film->stream || film->device_stalled)
        return 0;
    double end = (double)film->record.frames * film->record.rate_divisor / film->record.rate;
    pthread_mutex_lock(&film->lock);
    int pending = film->pending
        ? (double)(film->played + film->slot_frames[film->first]) / film->file.track_rate <= end
        : !film->feeder_done && (double)film->played / film->file.track_rate < end;
    pthread_mutex_unlock(&film->lock);
    return pending;
}

/* ---- A disk that is away ---- */

/* Has the picture and the sound stand still, or go on from the same place. */
static void film_set_standing(struct film *film, int stands)
{
    if (film->stands == stands)
        return;
    film->stands = stands;
    film->last_update = film_host_seconds();
    if (film->stream && film->running)
        IDirectSoundStream_Pause(film->stream, stands ? DSSTREAMPAUSE_PAUSE : DSSTREAMPAUSE_RESUME);
}

/* Looks for the disk once, after a read on either thread that failed with this error. The film stands still until the disk
   is there and the file open again, or until the file is given up. */
static void film_look_for_disk(struct film *film, int error)
{
    enum port_disk_answer answer = PORT_DISK_FAILS;
    film_set_standing(film, 1); /* before the look, which takes a moment */
    if (film_has(port_host_disc_wait))
        answer = port_host_disc_wait(&film->disk, error);
    if (answer == PORT_DISK_BACK && !film_file_again(film->name, &film->file.pictures)) {
        error = errno;
        answer = PORT_DISK_WAITS; /* the next look says whether this error is the disk's */
    }
    film->disk_error = error;
    film_set_standing(film, answer == PORT_DISK_WAITS);
    if (film->stands)
        return;
    pthread_mutex_lock(&film->lock);
    film->unreadable = answer == PORT_DISK_FAILS;
    film->picture_file_generation += answer == PORT_DISK_BACK;
    film->feeder_asks = 0;
    pthread_mutex_unlock(&film->lock);
}

/* Returns 1 while the film stands still because its disk is away. A call looks for the disk, once, if the film stands
   already or the feeder has asked for it. */
static int film_stands(struct film *film)
{
    int asks = film->stands, error = film->disk_error;
    if (!asks) {
        pthread_mutex_lock(&film->lock);
        asks = film->feeder_asks;
        error = film->feeder_error;
        pthread_mutex_unlock(&film->lock);
    }
    if (asks)
        film_look_for_disk(film, error);
    return film->stands;
}

/* Opens a film's file and reads its header. If its disk is away, waits as the runtime does for the game's own files. On
   failure returns 0 and sets *why. */
static int film_open_with_disk_wait(struct film_file *file, const char *name, const char **why)
{
    struct port_disk_wait disk = {0};
    enum port_disk_answer answer = PORT_DISK_FAILS;
    while (!film_file_open(file, name, why)) {
        const int error = errno;
        do {
            if (film_has(port_host_disc_wait))
                answer = port_host_disc_wait(&disk, error);
        } while (answer == PORT_DISK_WAITS);
        if (answer == PORT_DISK_FAILS)
            return 0;
    }
    return 1;
}

/* ---- Pictures ---- */

/* Decodes the next picture of the file. Returns 0 if the film stands still or has ended. */
static int film_decode_next(struct film *film)
{
    struct film_parts parts;
    int read, error;
    for (;;) {
        read = film_file_frame(&film->file, film->decoded, film->picture_buffer, &parts);
        error = errno;
        if (read || !error || film->unreadable)
            break;
        film_look_for_disk(film, error);
        if (film->stands)
            return 0;
    }
    if (read &&
        film_picture_decode(&film->pictures, parts.picture, parts.picture_bytes, film->record.width,
                            film->record.height, &film->picture)) {
        film->have_picture = 1;
        ++film->decoded;
        return 1;
    }
    /* The decoder may already have released the previous picture. */
    film->have_picture = 0;
    film->ended = 1;
    film_report_once(film->name, !read && error ? "the file can no longer be read: the film ends early"
        : film->decoded >= film->file.complete_frames
        ? "the file is cut off: the film ends early. Copy the bink folder of your copy of the game again"
        : "the file is damaged: the film ends early. Copy the bink folder of your copy of the game again");
    return 0;
}

/* Fills the tables that turn a pixel's luma and two chroma values into red, green and blue.
   The entries are scaled by 256 so conversion needs adds and one shift per in-range channel.
   The 128 added to luma rounds the result. Only revision k uses the full luma range. */
static void film_colors(struct film *film, int full_range)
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

/* Gives the film's memory back by the callback that the game had registered when the film opened. */
static void film_release_game_memory(struct film *film)
{
    void (__stdcall *release)(void *) = film->release;
    void *buffers = film->buffers_block, *block = film->block;
#ifdef PORT_APP
    /* Each call ends the run if the address does not fit in the game's four bytes. */
    PORT_APP_WORD(buffers);
    PORT_APP_WORD(block);
#endif
    if (!release)
        return;
    if (buffers)
        release(buffers);
    release(block);
}

/* Stops the sound and releases the stream, decoders, files, lock and film memory.
   It also handles a partially opened film. */
static void film_end(struct film *film)
{
    if (film_has(port_host_disc_wait_left))
        port_host_disc_wait_left(&film->disk);
    film_sound_stop(film);
    if (film->stream)
        film_stream_call(film->stream, release)(film->stream);
    film_decoder_close(&film->sounds);
    film_decoder_close(&film->pictures);
    film_file_close(&film->file);
    if (film->lock_ready)
        pthread_mutex_destroy(&film->lock);
    if (film->from_game) {
        film_release_game_memory(film);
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

/* Saves the game's sound device and the address of its opener.
   The player never calls the opener. film_may_sound only tests that neither is NULL. */
void __stdcall bink_register_sound_opener(void *open, void *device)
    __asm__("?bink_register_sound_opener@@Y" PORT_CC("G") "XPAX0@Z");
void __stdcall bink_register_sound_opener(void *open, void *device)
{
    film_sound_opener = open;
    film_sound_device = device;
}

/* Does nothing and returns NULL. The player never calls it.
   The game passes its address to bink_register_sound_opener to select the sound device.
   film_sound_make opens the stream when the film opens. */
void *__stdcall bink_on_direct_sound_open(void *device)
    __asm__("?bink_on_direct_sound_open@@Y" PORT_CC("G") "PAXPAX@Z");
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
    film_colors(film, (file->tag >> 24) == 'k');
    return NULL;
}

/* Opens a film for playback and returns its handle, or NULL on failure.
   On success, clear queued presses if the gamepad hook is present and
   try to start the feeder if there is a stream. It stays paused until film_start. */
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
    if (!film_open_with_disk_wait(&file, name, &why)) {
        film_note_file(name, NULL);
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
    film_note_file(name, &file);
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
    film_note_opened(film->name);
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

/* The first wait normally starts playback. Picture N is due after N - 1 periods.
   When the number wraps to 1, wait for the last picture's period before close or replay.
   Return 1 while waiting. Return 0 even while the film stands still because the game's
   wait loop draws nothing and reads no buttons. */
int __stdcall bink_is_frame_pending(void *movie) __asm__("?bink_is_frame_pending@@Y" PORT_CC("G") "HPAX@Z");
int __stdcall bink_is_frame_pending(void *movie)
{
    static const struct timespec moment = {0, film_picture_poll_ns};
    struct film *film = film_from_handle(movie);
    uint32_t periods;
    double left;
    if (!film || film->ended || film_stands(film))
        return 0;
    if (!film->running)
        film_start(film);
    periods = film->wrapped ? film->record.frames : film->record.number - 1;
    int held = film_update_clock(film);
    left = periods * film->period - film->heard;
    if (left <= 0 && !film_last_sound_pending(film))
        return 0;
    if (held || left <= 0 || left > FILM_SLEEP_THRESHOLD_SECONDS)
        nanosleep(&moment, NULL);
    return 1;
}

/* Decodes up to the picture that is due by the clock and leaves it ready for bink_copy_decoded_frame.
   If the film is not behind, that is the picture whose number the record holds.
   Decodes intervening pictures without showing them, film_skip_limit of them at most.
   Stop catch-up one picture short of the end so the next advance sets
   the number to the last picture, which the game tests for.
   Return 1 if decoding succeeds and skips showing at least one picture.
   Return 0 otherwise, including when decoding fails. While the film stands
   still nothing is decoded. */
int __stdcall bink_decode_current_frame(void *movie) __asm__("?bink_decode_current_frame@@Y" PORT_CC("G") "HPAX@Z");
int __stdcall bink_decode_current_frame(void *movie)
{
    struct film *film = film_from_handle(movie);
    uint32_t number, target;
    if (!film || film->ended || film->stands)
        return 0;
    if (film->wrapped)
        film_rewind(film);
    number = target = film->record.number;
    if (film->running && number < film->record.frames) {
        film_update_clock(film);
        double pictures = film->heard / film->period;
        uint32_t most = film->record.frames - 1, due;
        if (most - number > film_skip_limit)
            most = number + film_skip_limit;
        due = pictures >= (double)most ? most : (uint32_t)pictures + 1;
        if (due > number)
            target = due;
    } else if (!film->running && number > 1) {
        film_start(film); /* a caller that never waits still hears the film */
    }
    while (film->decoded < target) {
        if (film_decode_next(film))
            continue;
        if (!film->stands || film->decoded < number)
            return 0;
        target = film->decoded; /* the last one before the disk went */
    }
    film->skipped = target - number;
    film->record.last_number = target;
    return film->skipped != 0;
}

/* Moves the record's number past the picture decoded last.
   After the last picture the number wraps to 1 now, but the film rewinds only if the game
   asks for another picture. A film that ended early is reported as being at its last picture.
   The number stays as it is while the film stands still before that picture. */
void __stdcall bink_advance_movie_frame(void *movie) __asm__("?bink_advance_movie_frame@@Y" PORT_CC("G") "XPAX@Z");
void __stdcall bink_advance_movie_frame(void *movie)
{
    struct film *film = film_from_handle(movie);
    if (!film || (film->stands && film->decoded < film->record.number))
        return;
    if (film->ended) {
        film->record.number = film->record.frames;
    } else if (film->record.number >= film->record.frames) {
        film->record.number = 1;
        film->wrapped = 1;
    } else {
        film->record.number += 1 + film->skipped;
    }
    film->skipped = 0;
}

/* Copies the decoded picture to the destination as 32-bit pixels,
   with blue, green, red and 255 in that order.
   Clips the picture to the destination rows and pitch.
   If decoding fails after an earlier copy, leaves the destination
   untouched. Otherwise fills the clipped area with black if there
   is no decoded picture.
   Returns 1 for a decoded picture even if entirely clipped, 0 otherwise.
   A null destination or a pixel format other than film_surface_32 returns 0. */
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
            const uint8_t *luma = film->picture.plane[0] + (ptrdiff_t)row * film->picture.stored_row_length[0];
            const uint8_t *u = film->picture.plane[1] + (ptrdiff_t)(row / 2) * film->picture.stored_row_length[1];
            const uint8_t *v = film->picture.plane[2] + (ptrdiff_t)(row / 2) * film->picture.stored_row_length[2];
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
        film_report_close(movie);
        film_end(movie);
    }
}
