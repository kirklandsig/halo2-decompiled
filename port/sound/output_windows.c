/* Optional playback (stereo, or six speakers) on a Windows host through
   the wave calls of the system's multimedia library, loaded at run time by
   the port's one loader of those calls, the runtime's
   (port_host_wave_calls, port/runtime/host_wave.h), and the question to
   the system about its speaker setup. Windows only. */
#ifdef _WIN32
#include "host_output.h"
#include "../runtime/host_wave.h"
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Ten blocks of ten milliseconds go round, so the system holds at most
   100 ms ahead and a write waits at most that long. (Five, 50 ms, ran dry
   for a millisecond about once in two minutes when the output's thread was
   held up on a busy host under Wine.) A block the system has not given
   back after two seconds of looking means the device has stopped. A look
   counts for at most wave_look_ms however long it lasted, so a PC that
   slept, or a program that was held, does not use the patience up. */
enum { wave_blocks = 10, wave_patience_ms = 2000, wave_look_ms = 50 };

/* A real device can go away while the game runs, or not be there when it
   starts: a headset pulled out, a wireless one switched off, a driver
   replaced, another program that has the device to itself, a PC that
   slept. The system then refuses the next block, or never gives one back.
   The output lets such a device go, plays nothing, and asks for the
   default device again every second until one opens; the frames that come
   meanwhile are dropped. (With another device still there the system moves
   a stream of its default device over itself, and nothing is seen here.) */
enum { wave_again_ms = 1000, wave_said_most = 8 };

/* The loader keeps the library loaded for the rest of the process (a
   library's own thread may still be in its code after its close has
   returned), so the output keeps only its calls and its device. */
static const struct port_wave_calls *wave;
static void *device;

/* The blocks of one opened device. The system has them until it marks
   them done, so when a device that went away keeps some, all of them are
   left to it and the next device gets new ones. */
struct wave_set {
    struct port_wave_block blocks[wave_blocks];
    int16_t samples[wave_blocks][sound_output_most * sound_host_period];
    int handed[wave_blocks]; /* with the system and not yet taken back */
};
static struct wave_set *set;
static unsigned next;
static int started;
/* A device plays from the first block it is given. So that one late
   block cannot leave it dry at the start, it is held paused until it has
   all its blocks: from the open, and again after it ran dry. */
static int paused;
/* The channels the device was opened with: the output's, or two when it
   refused six (fold_down). */
static unsigned device_channels;
static uint64_t looked_ms; /* when a device was last asked for */
static unsigned said;      /* the lines about devices that came and went */

static uint64_t wave_now_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000u + (unsigned long)(now.tv_nsec / 1000000);
}

/* The system writes the state from a thread of its own. */
static int finished(const struct port_wave_block *block)
{
    return (*(const volatile unsigned long *)&block->flags & PORT_WAVE_DONE) != 0;
}

/* Takes a block back once the system is done with it, looking every
   millisecond; 0 when the patience runs out first. */
static int take_back(unsigned index)
{
    const struct timespec pause = {0, 1000000};
    uint64_t before = wave_now_ms();
    for (unsigned long waited = 0; set->handed[index] && !finished(&set->blocks[index]);) {
        if (waited >= wave_patience_ms)
            return 0;
        nanosleep(&pause, NULL);
        uint64_t now = wave_now_ms();
        waited += now - before < wave_look_ms ? (unsigned long)(now - before) : wave_look_ms;
        before = now;
    }
    if (set->handed[index]) {
        wave->out_unprepare(device, &set->blocks[index], sizeof(set->blocks[index]));
        set->handed[index] = 0;
    }
    return 1;
}

/* The device let go: it is asked to give everything back and is closed.
   A block it still keeps after that is the system's to write to for as
   long as it likes, so the set stays with it and is not used again. */
static void let_device_go(void)
{
    int kept = 0;
    wave->out_reset(device);
    for (unsigned i = 0; i < wave_blocks; ++i)
        if (set->handed[i]) {
            wave->out_unprepare(device, &set->blocks[i], sizeof(set->blocks[i]));
            kept |= !finished(&set->blocks[i]);
        }
    if (wave->out_close(device))
        kept = 1;
    if (!kept)
        free(set);
    set = NULL;
    device = NULL;
    paused = 0;
}

static void say(const char *text)
{
    if (said < wave_said_most)
        fprintf(stderr, "sound: windows output: %s%s\n", text,
                said + 1 == wave_said_most ? " (more of this is not said)" : "");
    ++said;
}

static int open_device(void);

/* The device failed: the output goes on without one (always 1, the
   frames are taken; wave_play looks for a device again). */
static int device_lost(void)
{
    let_device_go();
    looked_ms = wave_now_ms();
    say("the sound device stopped, looking for one every second");
    return 1;
}

/* Six speakers on a device that takes only two: the front pair, with the
   centre and the rear at the usual 0.707 (181 parts in 256) on their
   sides; the low frequency is left out. */
static void fold_down(int16_t *pair, const int16_t *six, unsigned frames)
{
    for (unsigned i = 0; i < frames; ++i, six += sound_output_most)
        for (unsigned side = 0; side < 2; ++side) {
            long sum = six[speaker_front_left + side] +
                       (six[speaker_centre] + (long)six[speaker_rear_left + side]) * 181 / 256;
            *pair++ = (int16_t)(sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum);
        }
}

static int wave_play(const int16_t *frames_in, unsigned frames)
{
    if (!device) {
        uint64_t now = wave_now_ms();
        if (now - looked_ms < wave_again_ms)
            return 1;
        looked_ms = now;
        if (!open_device())
            return 1;
        say("a sound device is there, playing on it");
    }
    struct port_wave_block *block = &set->blocks[next];
    if (!take_back(next))
        return device_lost();
    /* Every block handed over has played: the device ran dry before this one. */
    if (started && !paused) {
        int playing = 0;
        for (unsigned i = 0; i < wave_blocks; ++i)
            playing |= set->handed[i] && !finished(&set->blocks[i]);
        if (!playing) {
            sound_host_underrun();
            paused = !wave->out_pause(device);
        }
    }
    if (device_channels == sound_output_channels())
        memcpy(set->samples[next], frames_in, frames * device_channels * sizeof(*frames_in));
    else
        fold_down(set->samples[next], frames_in, frames);
    memset(block, 0, sizeof(*block));
    block->data = (char *)set->samples[next];
    block->length = frames * device_channels * sizeof(*frames_in);
    if (wave->out_prepare(device, block, sizeof(*block)))
        return device_lost();
    if (wave->out_write(device, block, sizeof(*block))) {
        wave->out_unprepare(device, block, sizeof(*block));
        return device_lost();
    }
    set->handed[next] = 1;
    started = 1;
    unsigned written = next;
    next = (next + 1) % wave_blocks;
    if (!paused) {
        /* The device holds only the block just handed over: this thread
           (or the write) was held up past every block before it, so the
           device ran dry or is about to. Counted as an underrun, and held
           paused until it has all its blocks again, so the reserve comes
           back (a device left playing would get its blocks one at a time,
           each just after the one before had played, while the thread
           stays slow). */
        int earlier = 0;
        for (unsigned i = 0; i < wave_blocks; ++i)
            earlier |= i != written && set->handed[i] && !finished(&set->blocks[i]);
        if (!earlier) {
            sound_host_underrun();
            paused = !wave->out_pause(device);
        }
    }
    if (paused) {
        /* the blocks waiting to play (a paused device finishes none) */
        unsigned out = 0;
        for (unsigned i = 0; i < wave_blocks; ++i)
            out += set->handed[i] && !finished(&set->blocks[i]);
        if (out == wave_blocks && wave->out_restart(device))
            return device_lost();
        paused = out < wave_blocks;
    }
    return 1;
}

/* The frames handed over and not played yet, a block at a time (the
   queue follows the device's clock with it); with no device there is no
   clock to follow. */
static unsigned wave_holding(void)
{
    unsigned frames = 0;
    if (!device)
        return sound_host_unknown;
    for (unsigned i = 0; i < wave_blocks; ++i)
        if (set->handed[i] && !finished(&set->blocks[i]))
            frames += set->blocks[i].length / (2 * device_channels);
    return frames;
}

/* After a run that played, the blocks still out are waited for in their
   order; then the device gives back whatever it holds and is closed. The
   library stays loaded. */
static void wave_finish(int played)
{
    if (!device)
        return;
    if (played && paused && wave->out_restart(device))
        played = 0;
    paused = 0;
    for (unsigned i = 0; played && i < wave_blocks; ++i)
        played = take_back((next + i) % wave_blocks);
    let_device_go();
}

/* The format the device is opened with. The stereo pair is the plain
   format. Six speakers take the system's extended format, as its public
   description of the wave format gives it: format tag 0xfffe, 22 more
   bytes after the plain format's 18 (16 valid bits, the speaker mask
   0x3f of front left, front right, centre, low frequency, rear left and
   rear right, in that order in each frame, and the plain PCM subformat's
   identifier). The system reads the format by its bytes, so the extension
   is written at the 18th whatever the plain record's own size. */
enum { wave_plain_bytes = 18, wave_extended_bytes = 40 };
static void shape_format(struct port_wave_format *plain, unsigned char *bytes, unsigned channels)
{
    static const unsigned char pcm[16] = {1, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
    const unsigned short valid = 16;
    const unsigned long mask = 0x3f;
    memset(bytes, 0, wave_extended_bytes);
    plain->kind = channels == 2 ? PORT_WAVE_PLAIN : 0xfffe;
    plain->channels = (unsigned short)channels;
    plain->rate = sound_output_rate;
    plain->bytes_a_second = sound_output_rate * 2 * channels;
    plain->step = (unsigned short)(2 * channels);
    plain->bits = 16;
    plain->more = channels == 2 ? 0 : wave_extended_bytes - wave_plain_bytes;
    if (channels != 2) {
        memcpy(bytes + wave_plain_bytes, &valid, 2);
        memcpy(bytes + wave_plain_bytes + 2, &mask, 4);
        memcpy(bytes + wave_plain_bytes + 6, pcm, sizeof(pcm));
    }
}

/* ---- The question to the system: its speaker setup, which is the format
   the system mixes in for its default output device (set in its sound
   settings), asked through the component library's calls (ole32.dll,
   loaded at run time; HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY names
   another library with the same calls, the sound test's stand-in): the
   device list's default output device for the console role, that device's
   audio client, and the client's mix format, as their public descriptions
   give them. Each object's first word points to its table of calls, each
   taking the object first (the first three of every table: the interface
   question, a reference more, a reference less). The library stays loaded
   for the rest of the process, as the wave calls' does (the objects' own
   threads may still be in its code). The component library is set up on
   the calling thread for the question and let go after it, unless the
   thread had it set up its own way already. */
struct component_id { unsigned long first; unsigned short second, third; unsigned char rest[8]; };
static const struct component_id device_list_class = {0xbcde0395, 0xe52f, 0x467c,
                                                      {0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e}};
static const struct component_id device_list_kind = {0xa95664d2, 0x9614, 0x4f35,
                                                     {0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6}};
static const struct component_id audio_client_kind = {0x1cb9ad4c, 0xdbfa, 0x4c32,
                                                      {0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2}};
/* the threading model asked for (any thread), the places an object may
   come from (all), the output direction and the console role, and the
   answer of a thread set up for one thread only */
enum { any_thread = 0, from_anywhere = 0x17, output_flow = 0, console_role = 0 };
#define other_setup ((long)0x80010106)
/* the calls' places in the tables */
enum { call_release = 2, call_default_device = 4, call_activate = 3, call_mix_format = 8 };
/* the speakers in a mask: the front pair and centre and low frequency, the
   rear pair, the side pair */
enum { front_four = 0xf, rear_pair = 0x30, side_pair = 0x600 };

typedef long(__stdcall *setup_call)(void *reserved, unsigned long model);
typedef void(__stdcall *let_go_call)(void);
typedef long(__stdcall *make_call)(const struct component_id *kind_of, void *outer, unsigned long places,
                                   const struct component_id *wanted, void **object);
typedef void(__stdcall *free_call)(void *memory);
typedef unsigned long(__stdcall *release_call)(void *self);
typedef long(__stdcall *default_device_call)(void *self, int flow, int role, void **device);
typedef long(__stdcall *activate_call)(void *self, const struct component_id *wanted, unsigned long places,
                                       void *settings, void **object);
typedef long(__stdcall *mix_format_call)(void *self, void **format);

static void *table_call(void *object, unsigned place)
{
    return (*(void ***)object)[place];
}

static void release(void *object)
{
    ((release_call)table_call(object, call_release))(object);
}

/* A mix format names its speakers in the extended format's mask (at byte
   20, after the 16 valid bits that follow the plain format's 18); a plain
   format names none and is the pair. */
static unsigned format_speakers(const unsigned char *format)
{
    unsigned kind = format[0] | format[1] << 8, more = format[16] | format[17] << 8;
    if (kind != 0xfffe || more < 22)
        return 2;
    unsigned long mask = format[20] | format[21] << 8 | (unsigned long)format[22] << 16 |
                         (unsigned long)format[23] << 24;
    int rear = (mask & rear_pair) == rear_pair || (mask & side_pair) == side_pair;
    return (mask & front_four) == front_four && rear ? 6 : 2;
}

unsigned sound_windows_speakers(void)
{
    static void *library;
    static char loaded[260];
    const char *path = getenv("HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY");
    const char *name = path && *path ? path : "ole32.dll";
    if (!library || strcmp(loaded, name)) {
        void *now = strlen(name) < sizeof(loaded) ? dlopen(name, RTLD_NOW) : NULL;
        if (!now)
            return 0;
        library = now;
        strcpy(loaded, name);
    }
    setup_call setup = (setup_call)dlsym(library, "CoInitializeEx");
    let_go_call let_go = (let_go_call)dlsym(library, "CoUninitialize");
    make_call make = (make_call)dlsym(library, "CoCreateInstance");
    free_call free_memory = (free_call)dlsym(library, "CoTaskMemFree");
    if (!setup || !let_go || !make || !free_memory)
        return 0;
    long began = setup(NULL, any_thread);
    if (began < 0 && began != other_setup)
        return 0;
    unsigned answer = 0;
    void *list = NULL, *device = NULL, *client = NULL, *format = NULL;
    if (make(&device_list_class, NULL, from_anywhere, &device_list_kind, &list) >= 0 && list) {
        if (((default_device_call)table_call(list, call_default_device))(list, output_flow, console_role, &device)
                >= 0 && device) {
            if (((activate_call)table_call(device, call_activate))(device, &audio_client_kind, from_anywhere, NULL,
                                                                   &client) >= 0 && client) {
                if (((mix_format_call)table_call(client, call_mix_format))(client, &format) >= 0 && format) {
                    answer = format_speakers(format);
                    free_memory(format);
                }
                release(client);
            }
            release(device);
        }
        release(list);
    }
    if (began >= 0)
        let_go();
    return answer;
}

/* The system's default device in the output's channels, held paused until
   its blocks are in; six channels a device refuses are tried as two. The
   call takes no notice (0). 0 when no device opens. */
static int open_device(void)
{
    static int told;
    union {
        struct port_wave_format plain;
        unsigned char bytes[wave_extended_bytes];
    } shape;
    unsigned channels = sound_output_channels();
    set = calloc(1, sizeof(*set));
    if (!set)
        return 0;
    for (device_channels = channels;; device_channels = 2) {
        shape_format(&shape.plain, shape.bytes, device_channels);
        device = NULL;
        if (!wave->out_open(&device, PORT_WAVE_DEFAULT_DEVICE, &shape.plain, 0, 0, 0) && device)
            break;
        device = NULL;
        if (device_channels == 2) {
            free(set);
            set = NULL;
            return 0;
        }
    }
    next = 0;
    started = 0;
    if (wave->out_pause(device)) {
        let_device_go();
        return 0;
    }
    paused = 1;
    if (device_channels != channels && !told) {
        fputs("sound: windows output: the device takes no six channels, playing them as two\n", stderr);
        told = 1;
    }
    return 1;
}

/* HALO2_PORT_SOUND_WINDOWS_LIBRARY names another library with the same
   calls to load in its place (the sound test's stand-in). NULL only when
   the library or one of its calls is missing: with no device to play on
   the output starts all the same and looks for one (above). */
const struct sound_sink *sound_windows_open(void)
{
    static const struct sound_host host = {"windows", wave_play, wave_finish, 0, wave_blocks * sound_host_period,
                                           wave_holding};
    wave = port_host_wave_calls(getenv("HALO2_PORT_SOUND_WINDOWS_LIBRARY"));
    device = NULL;
    /* the output's whole set, and the pause and restart that hold a new
       device still */
    if (!wave || !wave->output || !wave->out_pause || !wave->out_restart)
        return NULL;
    looked_ms = wave_now_ms();
    if (!open_device())
        say("no sound device to play on now, looking for one every second");
    return sound_host_start(&host);
}

#endif
