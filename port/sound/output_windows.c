/* Plays the mixer's stereo or six-channel sound through Windows' wave output.
   Start at sound_windows_open for setup and wave_play for each block.
   The runtime loads the wave calls (port/runtime/host_wave.h).
   sound_windows_speakers uses a separate COM query to find the default
   device's speaker layout. */
#ifdef _WIN32
#include "host_output.h"
#include "wave_file.h"
#include "bytes.h"
#include "../runtime/host_wave.h"
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../runtime/host_settings.h"
#include "../runtime/monotonic.h"

/* Ten blocks of ten milliseconds go round, so at most 100 ms of blocks
   wait for the system to give them back. A block the system has not given
   back after two seconds of looking means the device has stopped. A look
   counts for at most wave_look_ms however long it lasted, so a PC that
   slept, or a program that was held, does not use the patience up. */
enum { wave_blocks = 10, wave_patience_ms = 2000, wave_look_ms = 50 };

/* A missing device may refuse a write or stop returning blocks.
   Close it and report the failed write. The queue keeps the newest
   frames and retries the default device every second (host_output.c).
   Windows may move playback to another device without interrupting us. */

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
    uint32_t written; /* frames since this device opened */
    int handed[wave_blocks]; /* with the system and not yet taken back */
};
static struct wave_set *set;
static unsigned next;
static int started;
/* A device plays from the first block it is given. So that one late
   block cannot leave it dry at the start, it is held paused until it has
   its first_blocks: from the open, and again after it ran dry. */
static int paused;
/* The channels the device was opened with: the output's, or two when it
   refused six (sound_fold_down). */
static unsigned device_channels;

/* Returns true when Windows marks the block as done.
   Read the flag through volatile because Windows updates it on another thread. */
static int finished(const struct port_wave_block *block)
{
    return (*(const volatile unsigned long *)&block->flags & PORT_WAVE_DONE) != 0;
}

/* True while Windows still holds an unfinished block at INDEX. */
static int block_pending(unsigned index)
{
    return set->handed[index] && !finished(&set->blocks[index]);
}

/* Count pending blocks except SKIP. Pass wave_blocks to count them all. */
static unsigned count_pending(unsigned skip)
{
    unsigned count = 0;
    for (unsigned i = 0; i < wave_blocks; ++i)
        count += i != skip && block_pending(i);
    return count;
}

/* Takes a block back once the system is done with it, looking every
   millisecond; 0 when the patience runs out first. */
static int take_back(unsigned index)
{
    const struct timespec pause = {0, 1000000};
    uint64_t before = port_monotonic_ms();
    for (unsigned long waited = 0; block_pending(index);) {
        if (waited >= wave_patience_ms)
            return 0;
        nanosleep(&pause, NULL);
        uint64_t now = port_monotonic_ms();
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

/* The device failed: a write that fails (0) has the queue open another. */
static int device_lost(void)
{
    let_device_go();
    return 0;
}

/* As much as the queue keeps ahead: all ten by default, and fewer where the
   player asked for a shorter queue, to hear the sound sooner. */
static unsigned first_blocks(void)
{
    enum { least = 3 };
    unsigned blocks = sound_host_lead() / sound_host_period;
    return blocks < least ? least : blocks > wave_blocks ? wave_blocks : blocks;
}

static int wave_play(const int16_t *frames_in, unsigned frames)
{
    if (!device) /* none opened at the start */
        return 0;
    struct port_wave_block *block = &set->blocks[next];
    if (!take_back(next))
        return device_lost();

    /* Check whether the device ran dry before this write. */
    if (started && !paused && !count_pending(wave_blocks)) {
        sound_host_underrun();
        paused = !wave->out_pause(device);
    }
    if (device_channels == sound_output_channels())
        memcpy(set->samples[next], frames_in, frames * device_channels * sizeof(*frames_in));
    else
        sound_fold_down(set->samples[next], frames_in, frames);
    memset(block, 0, sizeof(*block));
    block->data = (char *)set->samples[next];
    block->length = frames * device_channels * sizeof(*frames_in);
    if (wave->out_prepare(device, block, sizeof(*block)))
        return device_lost();
    if (wave->out_write(device, block, sizeof(*block))) {
        wave->out_unprepare(device, block, sizeof(*block));
        return device_lost();
    }
    set->written += frames;
    set->handed[next] = 1;
    started = 1;
    unsigned submitted_index = next;
    next = (next + 1) % wave_blocks;
    if (!paused) {
        /* Check again after the write, which can itself take too long.
           If no earlier block remains, count an underrun and pause to
           rebuild the reserve. Otherwise a slow writer could keep the
           device just one block ahead of silence. */
        if (!count_pending(submitted_index)) {
            sound_host_underrun();
            paused = !wave->out_pause(device);
        }
    }
    if (paused) {
        /* the blocks waiting to play (a paused device finishes none) */
        unsigned out = count_pending(wave_blocks), wanted = first_blocks();
        if (out >= wanted && wave->out_restart(device))
            return device_lost();
        paused = out < wanted;
    }
    return 1;
}

/* Estimates how many frames Windows has accepted but has yet to play.
   A driver can return blocks before the sound is heard. Count that extra
   delay when the device reports its position in samples. */
static unsigned wave_holding(void)
{
    unsigned frames = 0;
    for (unsigned i = 0; i < wave_blocks; ++i)
        if (block_pending(i))
            frames += set->blocks[i].length / (2 * device_channels);
    struct port_wave_position position = {PORT_WAVE_SAMPLES, 0, 0};
    if (wave->out_position && !wave->out_position(device, &position, sizeof(position)) &&
        position.kind == PORT_WAVE_SAMPLES && position.samples) {
        /* Both counts wrap at 32 bits. Ignore a position ahead of the
           writes or further back than a device can stall. */
        uint32_t left = set->written - position.samples;
        if (left > frames && left <= wave_patience_ms * (sound_output_rate / 1000))
            return left;
    }
    return frames;
}

/* Tries to close the wave device even if draining it fails. With PLAYED set, it first
   tries to restart a paused device and waits for the remaining blocks in submission
   order until a restart or wait fails. */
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

/* Stereo uses plain PCM. Six channels use the extended format (0xfffe).
   Its 22 extra bytes hold the valid bit count, the speaker mask and the
   PCM identifier. Mask 0x3f gives front left, front right, centre, low
   frequency, rear left and rear right in that order.
   Write the extension at byte offset 18 regardless of struct padding. */
enum { wave_plain_bytes = 18, wave_extended_bytes = 40 };
static void shape_format(struct port_wave_format *plain, unsigned char *bytes, unsigned channels)
{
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
        memcpy(bytes + wave_plain_bytes + 6, sound_pcm_id, sizeof(sound_pcm_id));
    }
}

/* ---- Speaker detection ----
   Ask the default output device for the console role for its audio
   client, then read the speaker mask from the client's mix format.
   Return 6 or 2 channels, or 0 if the query fails.

   Load ole32.dll or the test library named by
   HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY. Keep it loaded because
   its threads may still be running. Balance each successful COM setup
   on this thread. An existing incompatible setup stays in place. */
#include "com_windows.h"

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
/* The slots in each COM method table start with QueryInterface, AddRef and Release at 0, 1 and 2. */
enum { call_default_device = 4, call_activate = 3, call_mix_format = 8 };
/* the speakers in a mask: the front pair and centre and low frequency, the
   rear pair, the side pair */
enum { front_four = 0xf, rear_pair = 0x30, side_pair = 0x600 };

typedef long(__stdcall *make_call)(const struct component_id *kind_of, void *outer, unsigned long places,
                                   const struct component_id *wanted, void **object);
typedef void(__stdcall *free_call)(void *memory);
typedef long(__stdcall *default_device_call)(void *self, int flow, int role, void **device);
typedef long(__stdcall *activate_call)(void *self, const struct component_id *wanted, unsigned long places,
                                       void *settings, void **object);
typedef long(__stdcall *mix_format_call)(void *self, void **format);

/* A mix format names its speakers in the extended format's mask (at byte
   20, after the 16 valid bits that follow the plain format's 18); a plain
   format names none and is the pair. */
static unsigned format_speakers(const unsigned char *format)
{
    unsigned kind = sound_le16(format), more = sound_le16(format + 16);
    if (kind != 0xfffe || more < 22)
        return 2;
    uint32_t mask = sound_le32(format + 20);
    int rear = (mask & rear_pair) == rear_pair || (mask & side_pair) == side_pair;
    return (mask & front_four) == front_four && rear ? 6 : 2;
}

unsigned sound_windows_speakers(void)
{
    static void *library;
    static char loaded[260];
    const char *path = port_setting("HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY");
    const char *name = path ? path : "ole32.dll";
    if (!library || strcmp(loaded, name)) {
        void *now = strlen(name) < sizeof(loaded) ? dlopen(name, RTLD_NOW) : NULL;
        if (!now)
            return 0;
        library = now;
        strcpy(loaded, name);
    }
    setup_call setup = (setup_call)dlsym(library, "CoInitializeEx");
    undo_call let_go = (undo_call)dlsym(library, "CoUninitialize");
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

/* Opens the default device without a callback and leaves it paused until
   its blocks are queued. Tries stereo if the device refuses six channels.
   Returns whether the device opened and paused. */
static int open_device(void)
{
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
    if (device_channels != channels)
        sound_tell_folded("windows");
    return 1;
}

const struct sound_host sound_windows_host = {"windows", wave_play, wave_finish, 0, wave_blocks * sound_host_period,
                                              wave_holding};

/* Opens the default Windows wave output. Returns 1 if the device opens
   and pauses, 0 if the attempt fails and can be retried, or -1 if the
   library or a required call is missing.
   HALO2_PORT_SOUND_WINDOWS_LIBRARY selects a replacement library with
   the same calls for the sound test. */
int sound_windows_open(void)
{
    wave = port_host_wave_calls(port_setting("HALO2_PORT_SOUND_WINDOWS_LIBRARY"));
    device = NULL;
    /* the output's whole set, and the pause and restart that hold a new
       device still */
    if (!wave || !wave->output || !wave->out_pause || !wave->out_restart)
        return -1;
    return open_device();
}

#endif
