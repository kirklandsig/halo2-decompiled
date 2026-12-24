/* The game's films: its film calls answered by a player that reads the
   film's container itself (film_file.h), decodes its pictures and its
   sound with FFmpeg's libraries loaded at run time (movie_decoder.h),
   plays the sound through the game's own sound device and keeps the
   pictures in step with it. Without the libraries, or without the file,
   an open fails with one line on the standard error and the game skips
   the film. */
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

/* The sound device's four calls for a film's stream, by the names the
   game's own files call them by, the device's word for how much later than
   it is mixed a sound is heard, and the runtime's calls: for a thread the
   port starts, and for the buttons that end a film. In an ELF program
   they are taken as they come: one without
   them (this folder's tests) still links, and a film is then silent and
   its sound's thread has no stack of the runtime's for a fault. A Windows
   object has no such reference that leaves its list of names as it is, so
   there the program has to have them. */
#ifdef __ELF__
#define FILM_OPTIONAL __attribute__((weak))
#define film_has(call) ((call) != NULL)
#else
#define FILM_OPTIONAL
#define film_has(call) 1
#endif
#define FILM_DEVICE_CALL(name, bytes) extern __typeof__(name) name PORT_SYMBOL(name, "_" #name "@" #bytes) FILM_OPTIONAL
FILM_DEVICE_CALL(IDirectSound_CreateSoundStream, 16);
FILM_DEVICE_CALL(IDirectSoundStream_Pause, 8);
FILM_DEVICE_CALL(IDirectSoundStream_SetMixBins, 8);
FILM_DEVICE_CALL(IDirectSoundStream_SetMixBinVolumes, 8);
extern __typeof__(port_host_fault_stack) port_host_fault_stack FILM_OPTIONAL;
extern __typeof__(sound_output_behind) sound_output_behind FILM_OPTIONAL;
extern __typeof__(port_gamepad_film) port_gamepad_film FILM_OPTIONAL;
extern __typeof__(port_gamepad_down) port_gamepad_down FILM_OPTIONAL;

/* A stream's own calls: the object begins with its table, and each call
   takes the object in ecx, at the places the game's own build calls. */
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

/* What the game reads at a film's handle: seven numbers and no other.
   The pictures are counted from 1; NUMBER is the one the next step
   decodes. */
struct film_record {
    uint32_t width, height, frames, number, last_number, rate, rate_divisor;
};

/* The sound waits for the device in slots of this many frames, each given
   to the device as one packet: about a second and a third at the films'
   rate. The device's word for a packet says when it has played, which is
   the film's clock, so a slot is short. */
enum { film_slots = 128, film_slot_frames = 512 };
/* The most pictures one step passes over when the film is behind its
   sound: each still has to be decoded, and the game looks at its buttons
   once a step. */
enum { film_most_passed = 30 };
/* How far the clock may run before the sound it has seen played, and how
   long the device may take nothing before the clock goes on without it. */
#define FILM_CLOCK_SLACK 0.010
#define FILM_DEVICE_PATIENCE 1.0
/* The picture kind the game asks for, in the low bits of the copy's
   flags: 32 bits a pixel, blue first, the fourth byte not used. */
enum { film_surface_32 = 3 };

struct film {
    struct film_record record; /* first: the game reads it at the handle */
    void *block, *rooms_block; /* what the game's memory gave, as it gave it */
    void (__stdcall *give)(void *);
    int from_game, locked;
    char name[96];
    struct film_file file;
    struct film_decoder pictures, sounds;
    struct film_picture picture; /* the last one decoded */
    uint8_t *picture_room, *sound_room;
    uint32_t decoded;            /* the pictures decoded so far */
    uint32_t passed;             /* the pictures the last step passed over */
    int have_picture, copied, ended, wrapped;
    int luma[256], red[256], green_u[256], green_v[256], blue[256];

    /* the clock, the game's thread's alone */
    int running, lost;
    double time, heard, seen, period, moved, opened;
    uint64_t played_seen;

    /* the sound */
    LPDIRECTSOUNDSTREAM stream;
    unsigned channels;
    int16_t *slots;
    DWORD status[film_slots];
    uint32_t slot_frames[film_slots];
    DSMIXBINVOLUMEPAIR outputs[8];
    unsigned output_count;
    pthread_t feeder;
    int feeding;
    int16_t *filling; /* the feeder's own: the slot it fills, how far, */
    unsigned filled;  /* and all the frames it has been given */
    uint64_t taken;
    pthread_mutex_t lock;    /* guards what follows, between the two threads */
    int stop, over;
    unsigned first, pending; /* the oldest slot the device has, and how many */
    uint64_t played;         /* the frames of the slots the device has finished */
};

/* ---- what the game gave before any film ---- */

typedef void *(__stdcall *film_allocate)(DWORD);
typedef void (__stdcall *film_release)(void *);
static film_allocate film_take;
static film_release film_give;
static void *film_sound_opener, *film_sound_device;

/* The films that are open. The game has one at a time. A handle that is
   not one of them is left alone, whatever call it comes with: the game's
   own end of a film closes whatever its handle holds. */
enum { film_most_open = 4 };
static struct film *film_open[film_most_open];
static pthread_mutex_t film_open_lock = PTHREAD_MUTEX_INITIALIZER;

/* FILM put in the place of BEFORE in the list (either may be NULL): 1 when
   BEFORE was there. */
static int film_listed(struct film *before, struct film *film)
{
    unsigned i;
    int found = 0;
    pthread_mutex_lock(&film_open_lock);
    for (i = 0; i < film_most_open && !found; ++i) {
        if (film_open[i] == before) {
            film_open[i] = film;
            found = 1;
        }
    }
    pthread_mutex_unlock(&film_open_lock);
    return found;
}

static struct film *film_of(void *movie)
{
    return movie && film_listed(movie, movie) ? movie : NULL;
}

/* One line on the standard error for a film that is not shown or that
   stops, each line once for each name in a run: the film behind the menu
   is asked for again whenever the menu has been left alone. */
static void film_say(const char *name, const char *why)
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

/* The start had no film to show (NONE), or has shown one. Without one the
   game copies its menu's map under its loading screen, at every start, where
   the film would have hidden it; a player who sees that each time finds the
   reason in the log. */
static void film_say_start(int none)
{
    static int said;
    if (!__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED) && none)
        fprintf(stderr, "film: with no film to show, each start has the game's loading screen for some seconds, and then "
                "a dark picture before the title: that is as it should be\n");
}

/* Memory of the game's, where it has given its two calls, cleared: with
   16 more bytes than asked, so that what is used starts on a boundary
   whatever the game's call gives. *BLOCK is what to give back. */
static void *film_room(size_t bytes, void **block)
{
    size_t all = bytes + 16;
    *block = all > 0x7fffffff ? NULL : film_take ? film_take((DWORD)all) : malloc(all);
    if (!*block)
        return NULL;
    memset(*block, 0, all);
    return (void *)(((uintptr_t)*block + 15) & ~(uintptr_t)15);
}

static double film_host_seconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec * 1e-9;
}

/* The game closes a film before its last picture: at a button, or because
   it goes on to something else. One line says when, and which buttons the
   game's last look had down: a player who saw no film has pressed nothing
   that they know of. The film behind the menu comes again and again, so
   the lines end after a while. */
static void film_say_closed(const struct film *film)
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

/* ---- the sound ---- */

/* The slots the device has finished, the oldest first. Under the lock.
   The device writes a packet's word as it finishes the packet or throws
   it away, on a thread of its own; the word is read whole, as the game
   reads its own packets'. */
static void film_sound_collect(struct film *film)
{
    while (film->pending &&
           __atomic_load_n(&film->status[film->first], __ATOMIC_ACQUIRE) != XMEDIAPACKET_STATUS_PENDING) {
        film->played += film->slot_frames[film->first];
        film->first = (film->first + 1) % film_slots;
        --film->pending;
    }
}

/* The device takes its own steps when it is asked something: on a host
   whose sound has no thread of its own this keeps the film's packets
   moving. */
static void film_sound_ask(struct film *film)
{
    DWORD status;
    film_stream_call(film->stream, status)(film->stream, &status);
}

/* The feeder's: the slot it has filled goes to the device. 0 when the
   device refuses it, which ends the sound. */
static int film_sound_send(struct film *film)
{
    XMEDIAPACKET packet;
    unsigned slot;
    HRESULT taken;
    memset(&packet, 0, sizeof(packet));
    pthread_mutex_lock(&film->lock);
    slot = (film->first + film->pending) % film_slots;
    packet.pvBuffer = PORT_STORE(film->filling);
    packet.dwMaxSize = film->filled * film->channels * 2;
    packet.pdwStatus = PORT_STORE(&film->status[slot]);
    __atomic_store_n(&film->status[slot], XMEDIAPACKET_STATUS_PENDING, __ATOMIC_RELEASE);
    taken = film_stream_call(film->stream, submit)(film->stream, &packet, NULL);
    if (taken == S_OK) {
        film->slot_frames[slot] = film->filled;
        ++film->pending;
    }
    pthread_mutex_unlock(&film->lock);
    film->filling = NULL;
    film->filled = 0;
    return taken == S_OK;
}

/* The feeder's: a slot the device does not have, waited for. NULL when
   the film is closing. */
static int16_t *film_sound_slot(struct film *film)
{
    static const struct timespec moment = {0, 4000000};
    for (;;) {
        unsigned slot, pending;
        int stop;
        pthread_mutex_lock(&film->lock);
        film_sound_collect(film);
        stop = film->stop;
        pending = film->pending;
        slot = (film->first + film->pending) % film_slots;
        pthread_mutex_unlock(&film->lock);
        if (stop)
            return NULL;
        if (pending < film_slots)
            return film->slots + (size_t)slot * film_slot_frames * film->channels;
        nanosleep(&moment, NULL);
        film_sound_ask(film);
    }
}

/* The feeder's: decoded sound into the slots, each full one sent. */
static int film_sound_take(void *context, const int16_t *samples, unsigned frames)
{
    struct film *film = context;
    while (frames) {
        unsigned count;
        if (!film->filling && (film->filling = film_sound_slot(film)) == NULL)
            return 0;
        count = film_slot_frames - film->filled < frames ? film_slot_frames - film->filled : frames;
        memcpy(film->filling + (size_t)film->filled * film->channels, samples,
               (size_t)count * film->channels * sizeof(*samples));
        film->filled += count;
        film->taken += count;
        samples += (size_t)count * film->channels;
        frames -= count;
        if (film->filled == film_slot_frames && !film_sound_send(film))
            return 0;
    }
    return 1;
}

/* The sound's own thread: every frame's sound packet read, decoded and
   queued, as far ahead of the device as the slots reach. A packet says how
   much sound it holds; what the decoder gives less than that (a damaged
   packet) is made up with silence, so that the sound after it keeps its
   place against the pictures. */
static void *film_feeder(void *given)
{
    static const int16_t silence[256 * 2];
    struct film *film = given;
    uint32_t frame, bytes;
    int good = 1;
    if (film_has(port_host_fault_stack))
        port_host_fault_stack();
    for (frame = 0; good && frame < film->file.whole; ++frame) {
        uint64_t until;
        if (!film_file_sound(&film->file, frame, film->sound_room, &bytes))
            break;
        if (!bytes)
            continue;
        until = film->taken + film_word(film->sound_room) / (2 * film->channels);
        good = film_sound_decode(&film->sounds, film->sound_room, bytes, film->channels,
                                 (unsigned)(until - film->taken), film_sound_take, film);
        while (good && film->taken < until)
            good = film_sound_take(film, silence, until - film->taken < 256 ? (unsigned)(until - film->taken) : 256);
        if (good) {
            pthread_mutex_lock(&film->lock);
            good = !film->stop;
            pthread_mutex_unlock(&film->lock);
        }
    }
    if (good && film->filling && film->filled)
        film_sound_send(film);
    pthread_mutex_lock(&film->lock);
    film->over = 1;
    pthread_mutex_unlock(&film->lock);
    return NULL;
}

/* The feeder started from the film's first frame, the stream waiting. */
static void film_sound_start(struct film *film)
{
    if (!film->stream)
        return;
    film->stop = film->over = film->lost = 0;
    film->first = film->pending = film->filled = 0;
    film->filling = NULL;
    film->played = film->played_seen = film->taken = 0;
    IDirectSoundStream_Pause(film->stream, DSSTREAMPAUSE_PAUSE);
    film->feeding = pthread_create(&film->feeder, NULL, film_feeder, film) == 0;
    if (!film->feeding) {
        film->over = 1;
        film_say(film->name, "its sound has no thread to come from: the film is silent");
    }
#ifdef __linux__
    else
        pthread_setname_np(film->feeder, "film sound"); /* so a run's figures can tell it apart */
#endif
}

/* The feeder ended, and what the device still had thrown away. */
static void film_sound_stop(struct film *film)
{
    if (!film->stream)
        return;
    if (film->feeding) {
        pthread_mutex_lock(&film->lock);
        film->stop = 1;
        pthread_mutex_unlock(&film->lock);
        pthread_join(film->feeder, NULL);
        film->feeding = 0;
    }
    film_stream_call(film->stream, flush)(film->stream);
    film_library.restart(film->sounds.context);
}

/* A level of the game's is a share of 32768, the device's a hundredth of
   a decibel below full. */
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

void *__stdcall bink_on_direct_sound_open(void *device) __asm__("?bink_on_direct_sound_open@@Y" PORT_CC("G") "PAXPAX@Z");

/* The film's sound made ready on the device the game chose: its decoder
   and the stream, and what the slots need added to *ROOMS. Without one of
   them the film is silent and keeps time by the host's clock. */
static void film_sound_make(struct film *film, size_t *rooms)
{
    WAVEFORMATEX format;
    DSSTREAMDESC description;
#ifdef __aarch64__
    DWORD stream = 0;
#endif
    DSMIXBINS outputs;
    const char *why = NULL;
    film->channels = film->file.track_flags & film_track_stereo ? 2 : 1;
    if (!film->file.tracks || !film_sound_device || film_sound_opener != (void *)bink_on_direct_sound_open ||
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
    else if (IDirectSound_CreateSoundStream((LPDIRECTSOUND)film_sound_device, &description, &film->stream, NULL) != S_OK ||
             !film->stream)
#endif
        why = "the sound device does not take its sound: the film is silent";
    if (why) {
        film->stream = NULL;
        film_decoder_close(&film->sounds);
        film_say(film->name, why);
        return;
    }
#ifdef __aarch64__
    film->stream = PORT_LOAD(LPDIRECTSOUNDSTREAM, stream);
#endif
    /* the two front speakers at full level until the game says otherwise */
    film->outputs[0].dwMixBin = 0;
    film->outputs[1].dwMixBin = 1;
    film->output_count = 2;
    outputs.dwMixBinCount = film->output_count;
    outputs.lpMixBinVolumePairs = PORT_STORE(film->outputs);
    IDirectSoundStream_SetMixBins(film->stream, &outputs);
    *rooms += (size_t)film_slots * film_slot_frames * film->channels * sizeof(int16_t);
}

/* ---- the clock ---- */

/* The clock starts with the sound: at the game's first wait for a
   picture. */
static void film_start(struct film *film)
{
    film->running = 1;
    film->time = film->heard = 0;
    film->seen = film->moved = film_host_seconds();
    if (film->stream)
        IDirectSoundStream_Pause(film->stream, DSSTREAMPAUSE_RESUME);
}

/* The film's time in seconds: the place in the film whose sound is heard
   now. The sound's own time runs with the host's clock and is held to the
   device: never before what the device has finished, and never past the end
   of the packet the device plays, so pictures wait for a sound that is late
   and are passed over for one that is ahead, and the sound is never hurried
   or held. When the sound has all played, or the film has none, or the
   device takes nothing for a second, the host's clock alone is the film's.
   What the device mixes is heard only when the host has played what it
   still had before it, about a tenth of a second on, and a picture has to
   be seen with the sound that is heard. So the film's time is that much
   behind the sound's own, whatever the host says it is at the moment (a
   wireless headset has more), and it never goes back: the first picture
   stays until its sound has come through. */
static double film_now(struct film *film)
{
    double host, time;
    if (!film->running)
        return film->heard;
    host = film_host_seconds();
    time = film->time + (host - film->seen);
    if (film->stream && !film->lost) {
        uint64_t played;
        unsigned pending;
        int over;
        film_sound_ask(film);
        pthread_mutex_lock(&film->lock);
        film_sound_collect(film);
        played = film->played;
        pending = film->pending;
        over = film->over;
        pthread_mutex_unlock(&film->lock);
        double low = (double)played / film->file.track_rate;
        if (time < low)
            time = low;
        if (pending || !over) {
            double high = low + (double)film_slot_frames / film->file.track_rate + FILM_CLOCK_SLACK;
            if (time > high)
                time = high;
            if (played != film->played_seen || !pending) {
                film->played_seen = played;
                film->moved = host;
            } else if (host - film->moved > FILM_DEVICE_PATIENCE) {
                film->lost = 1;
                film_say(film->name, "the sound device takes none of its sound: the film goes on by the clock");
            }
        }
    }
    film->time = time;
    film->seen = host;
    if (film->stream && !film->lost && film_has(sound_output_behind))
        time -= (double)sound_output_behind() / sound_output_rate;
    if (film->heard < time)
        film->heard = time;
    return film->heard;
}

/* ---- the pictures ---- */

/* The next picture decoded: 0, with the film ended there, when the file
   gives out or the decoder refuses it. */
static int film_decode_next(struct film *film)
{
    struct film_parts parts;
    if (film_file_frame(&film->file, film->decoded, film->picture_room, &parts) &&
        film_picture_decode(&film->pictures, parts.picture, parts.picture_bytes, film->record.width,
                            film->record.height, &film->picture)) {
        film->have_picture = 1;
        ++film->decoded;
        return 1;
    }
    /* what the decoder held of the last picture is gone with its refusal */
    film->have_picture = 0;
    film->ended = 1;
    film_say(film->name, film->decoded >= film->file.whole ? "the file is cut off: the film ends early. Copy the bink folder of your copy of the game again"
                                                           : "the file is damaged: the film ends early. Copy the bink folder of your copy of the game again");
    return 0;
}

/* The numbers that turn a picture's brightness and colour differences
   into red, green and blue, 256 times too large: the films before the
   newest revision keep brightness between 16 and 235, the newest uses
   all of a byte. */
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

/* The film begins again: the game went past its last picture and asks
   for more. */
static void film_rewind(struct film *film)
{
    film_sound_stop(film);
    film_library.restart(film->pictures.context);
    film->decoded = film->passed = 0;
    film->wrapped = film->running = 0;
    film->time = film->heard = 0;
    film_sound_start(film);
}

/* Everything of a film given back, whatever of it there is. */
static void film_end(struct film *film)
{
    film_sound_stop(film);
    if (film->stream)
        film_stream_call(film->stream, release)(film->stream);
    film_decoder_close(&film->sounds);
    film_decoder_close(&film->pictures);
    film_file_close(&film->file);
    if (film->locked)
        pthread_mutex_destroy(&film->lock);
    if (film->from_game) {
        void (__stdcall *give)(void *) = film->give;
        void *rooms = film->rooms_block, *block = film->block;
#ifdef PORT_APP
		PORT_APP_WORD(rooms);
		PORT_APP_WORD(block);
#endif
        if (give && rooms)
            give(rooms);
        if (give)
            give(block);
    } else {
        free(film->rooms_block);
        free(film->block);
    }
}

/* ---- the game's calls ---- */

/* The game offers its own memory for a film's buffers: the film's record
   and its list of pictures, the two rooms a frame is read into and the
   sound's slots come from it. What the decoding libraries take for
   themselves they take from the host, as they have no call for another. */
int __stdcall BinkSetMemory(film_allocate allocate, film_release release)
    __asm__("?BinkSetMemory@@Y" PORT_CC("G") "HP6" PORT_CC("G") "PAXK@ZP6" PORT_CC("G") "XPAX@Z@Z");
int __stdcall BinkSetMemory(film_allocate allocate, film_release release)
{
    film_take = allocate;
    film_give = release;
    return 0;
}

/* The game names its sound device and the call below as the way to it. */
void __stdcall bink_register_sound_opener(void *open, void *device) __asm__("?bink_register_sound_opener@@Y" PORT_CC("G") "XPAX0@Z");
void __stdcall bink_register_sound_opener(void *open, void *device)
{
    film_sound_opener = open;
    film_sound_device = device;
}

/* The game only hands this call's address on, as the kind of sound it
   wants; a film's sound is opened with the film. */
void *__stdcall bink_on_direct_sound_open(void *device)
{
    (void)device;
    return NULL;
}

void *__stdcall bink_open_movie(const char *name, DWORD flags)
    __asm__("?bink_open_movie@@Y" PORT_CC("G") "PAXPBDK@Z");
void *__stdcall bink_open_movie(const char *name, DWORD flags)
{
    struct film_file file;
    struct film *film;
    const char *why;
    void *block;
    size_t rooms, room;
    (void)flags; /* how the console was to read the disc; nothing here depends on it */
    if (!name)
        return NULL;
    if (!film_file_open(&file, name, &why)) {
        film_say(name, why);
        if (!strcmp(why, "the file is not there"))
            film_say_start(1);
        return NULL;
    }
    if ((why = film_library_ready()) != NULL) {
        film_file_close(&file);
        film_say("the game's films are skipped", why);
        film_say_start(1);
        return NULL;
    }
    film = film_room(sizeof(*film) + film_file_index_bytes(&file), &block);
    if (!film) {
        film_file_close(&file);
        film_say(name, "the game has no memory for it");
        return NULL;
    }
    film->block = block;
    film->from_game = film_take != NULL;
    film->give = film_give;
    film->file = file;
    snprintf(film->name, sizeof(film->name), "%s", name);
    film->locked = pthread_mutex_init(&film->lock, NULL) == 0;
    why = "the host has no lock for it";
    if (!film->locked || !film_file_read_index(&film->file, (uint32_t *)(film + 1), &why))
        goto bad;
    why = "the decoder does not take it";
    if (!film_picture_open(&film->pictures, file.tag, file.picture_flags, file.width, file.height))
        goto bad;
    /* a frame's room ends with the margin the library reads past a buffer,
       and each room starts on a boundary */
    room = ((size_t)film->file.largest + library_margin + 15) & ~(size_t)15;
    rooms = 2 * room;
    film_sound_make(film, &rooms);
    why = "the game has no memory for it";
    film->picture_room = film_room(rooms, &film->rooms_block);
    if (!film->picture_room)
        goto bad;
    film->sound_room = film->picture_room + room;
    film->slots = (int16_t *)(film->sound_room + room);
    film->record.width = file.width;
    film->record.height = file.height;
    film->record.frames = file.frames;
    film->record.number = 1;
    film->record.rate = file.rate;
    film->record.rate_divisor = file.rate_divisor;
    film->period = (double)file.rate_divisor / (double)file.rate;
    film_colours(film, (file.tag >> 24) == 'k');
    why = "too many films are open";
    if (!film_listed(NULL, film))
        goto bad;
    film->opened = film_host_seconds();
    film_say_start(0);
    if (film_has(port_gamepad_film))
        port_gamepad_film(1);
    film_sound_start(film);
    return film;
bad:
    film_say(name, why);
    film_end(film);
    return NULL;
}

/* The outputs of a film's sound track: the device's mix bins it plays
   to, each at full level. The films have one track, the first. */
int __stdcall bink_track_set_mix_bins(void *movie, DWORD track, DWORD *bins, DWORD count)
    __asm__("?bink_track_set_mix_bins@@Y" PORT_CC("G") "HPAXKPAKK@Z");
int __stdcall bink_track_set_mix_bins(void *movie, DWORD track, DWORD *bins, DWORD count)
{
    struct film *film = film_of(movie);
    DSMIXBINS outputs;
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
    outputs.dwMixBinCount = film->output_count;
    outputs.lpMixBinVolumePairs = PORT_STORE(film->outputs);
    IDirectSoundStream_SetMixBins(film->stream, &outputs);
    return 1;
}

/* The level of each output named, of those the track plays to. The game
   sets them once, as it opens a film; a change while the film plays is
   taken as well, and the device carries the sound over to the new level
   without a step. */
int __stdcall bink_track_set_bin_volumes(void *movie, DWORD track, DWORD *bins, LONG *volumes, DWORD count)
    __asm__("?bink_track_set_bin_volumes@@Y" PORT_CC("G") "HPAXKPAKPAJK@Z");
int __stdcall bink_track_set_bin_volumes(void *movie, DWORD track, DWORD *bins, LONG *volumes, DWORD count)
{
    struct film *film = film_of(movie);
    DSMIXBINS outputs;
    DWORD i;
    unsigned j;
    if (!film || track || !bins || !volumes || !film->stream)
        return 0;
    for (i = 0; i < count; ++i)
        for (j = 0; j < film->output_count; ++j)
            if (film->outputs[j].dwMixBin == bins[i])
                film->outputs[j].lVolume = film_level(volumes[i]);
    outputs.dwMixBinCount = film->output_count;
    outputs.lpMixBinVolumePairs = PORT_STORE(film->outputs);
    IDirectSoundStream_SetMixBinVolumes(film->stream, &outputs);
    return 1;
}

/* The game asks this again and again until the answer is 0: the next
   picture's time has come. Picture N is due N - 1 pictures' time after
   the clock started. The call sleeps a moment while there is time, so
   the game's asking does not keep a processor busy. */
int __stdcall bink_is_frame_pending(void *movie) __asm__("?bink_is_frame_pending@@Y" PORT_CC("G") "HPAX@Z");
int __stdcall bink_is_frame_pending(void *movie)
{
    static const struct timespec moment = {0, 1000000};
    struct film *film = film_of(movie);
    double left;
    if (!film || film->ended || film->wrapped)
        return 0;
    if (!film->running)
        film_start(film);
    left = (double)(film->record.number - 1) * film->period - film_now(film);
    if (left <= 0)
        return 0;
    if (left > 0.002)
        nanosleep(&moment, NULL);
    return 1;
}

/* The first step for a picture: it is decoded. A film that is behind its
   clock passes over the pictures whose time has gone, but never over the
   last, which the game has to see to end the film. 1 when pictures were
   passed over. */
int __stdcall bink_decode_current_frame(void *movie) __asm__("?bink_decode_current_frame@@Y" PORT_CC("G") "HPAX@Z");
int __stdcall bink_decode_current_frame(void *movie)
{
    struct film *film = film_of(movie);
    uint32_t number, target;
    if (!film || film->ended)
        return 0;
    if (film->wrapped)
        film_rewind(film);
    number = target = film->record.number;
    if (film->running && number < film->record.frames) {
        double pictures = film_now(film) / film->period;
        uint32_t most = film->record.frames - 1, due;
        if (most - number > film_most_passed)
            most = number + film_most_passed;
        due = pictures >= (double)most ? most : (uint32_t)pictures + 1;
        if (due > number)
            target = due < most ? due : most;
    } else if (!film->running && number > 1) {
        film_start(film); /* a caller that never waits still hears the film */
    }
    while (film->decoded < target)
        if (!film_decode_next(film))
            return 0;
    film->passed = target - number;
    film->record.last_number = target;
    return film->passed != 0;
}

/* The second step: on to the next picture. After the last one the count
   begins again at 1, as the game's own loop expects; the film's start is
   read again only if the game then asks for a picture. A film that ended
   early says it is at its last picture, which ends it for the game. */
void __stdcall bink_advance_movie_frame(void *movie) __asm__("?bink_advance_movie_frame@@Y" PORT_CC("G") "XPAX@Z");
void __stdcall bink_advance_movie_frame(void *movie)
{
    struct film *film = film_of(movie);
    if (!film)
        return;
    if (film->ended) {
        film->record.number = film->record.frames;
    } else if (film->record.number >= film->record.frames) {
        film->record.number = 1;
        film->wrapped = 1;
        film->running = 0;
        film->time = film->heard = 0;
    } else {
        film->record.number += 1 + film->passed;
    }
    film->passed = 0;
}

/* The picture decoded last put into the game's surface: 32 bits a pixel
   (blue, green, red, and a byte that is not used, set to 255), a row of
   the film at each PITCH bytes from DESTINATION, the film's corner at
   column X and row Y, nothing outside the surface's HEIGHT rows or past a
   row's end. 1 when the picture is there. A film that ended early leaves
   its last picture where it is, or black where it had none. */
int __stdcall bink_copy_decoded_frame(void *movie, void *destination, LONG pitch, LONG height,
                              LONG x, LONG y, DWORD flags)
    __asm__("?bink_copy_decoded_frame@@Y" PORT_CC("G") "HPAX0JJJJK@Z");
int __stdcall bink_copy_decoded_frame(void *movie, void *destination, LONG pitch, LONG height,
                              LONG x, LONG y, DWORD flags)
{
    struct film *film = film_of(movie);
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
    if (movie && film_listed(movie, NULL)) {
        film_say_closed(movie);
        if (film_has(port_gamepad_film))
            port_gamepad_film(0);
        film_end(movie);
    }
}
