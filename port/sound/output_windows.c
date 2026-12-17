/* Optional playback (stereo, or six speakers) on a Windows host through
   the wave calls of the system's multimedia library, loaded at run time by
   the port's one loader of those calls, the runtime's
   (port_host_wave_calls, port/runtime/host_wave.h). Windows only. */
#ifdef _WIN32
#include "host_output.h"
#include "../runtime/host_wave.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Ten blocks of ten milliseconds go round, so the system holds at most
   100 ms ahead and a write waits at most that long. (Five, 50 ms, ran dry
   for a millisecond about once in two minutes when the output's thread was
   held up on a busy host under Wine.) A block the system has not given
   back two seconds later means the device has stopped. */
enum { wave_blocks = 10, wave_patience_ms = 2000 };

/* The loader keeps the library loaded for the rest of the process (a
   library's own thread may still be in its code after its close has
   returned), so the output keeps only its calls and its device. */
static const struct port_wave_calls *wave;
static void *device;

static struct port_wave_block blocks[wave_blocks];
static int16_t samples[wave_blocks][sound_output_most * sound_host_period];
static int handed[wave_blocks]; /* with the system and not yet taken back */
static unsigned next;
static int started;
/* A device plays from the first block it is given. So that one late
   block cannot leave it dry at the start, it is held paused until it has
   all its blocks: from the open, and again after it ran dry. */
static int paused;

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
    for (unsigned waited = 0; handed[index] && !finished(&blocks[index]); ++waited) {
        if (waited >= wave_patience_ms)
            return 0;
        nanosleep(&pause, NULL);
    }
    if (handed[index]) {
        wave->out_unprepare(device, &blocks[index], sizeof(blocks[index]));
        handed[index] = 0;
    }
    return 1;
}

static int wave_play(const int16_t *frames_in, unsigned frames)
{
    struct port_wave_block *block = &blocks[next];
    if (!take_back(next))
        return 0;
    /* Every block handed over has played: the device ran dry before this one. */
    if (started && !paused) {
        int playing = 0;
        for (unsigned i = 0; i < wave_blocks; ++i)
            playing |= handed[i] && !finished(&blocks[i]);
        if (!playing) {
            sound_host_underrun();
            paused = !wave->out_pause(device);
        }
    }
    memcpy(samples[next], frames_in, frames * sound_output_channels() * sizeof(*frames_in));
    memset(block, 0, sizeof(*block));
    block->data = (char *)samples[next];
    block->length = frames * sound_output_channels() * sizeof(*frames_in);
    if (wave->out_prepare(device, block, sizeof(*block)))
        return 0;
    if (wave->out_write(device, block, sizeof(*block))) {
        wave->out_unprepare(device, block, sizeof(*block));
        return 0;
    }
    handed[next] = 1;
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
            earlier |= i != written && handed[i] && !finished(&blocks[i]);
        if (!earlier) {
            sound_host_underrun();
            paused = !wave->out_pause(device);
        }
    }
    if (paused) {
        /* the blocks waiting to play (a paused device finishes none) */
        unsigned out = 0;
        for (unsigned i = 0; i < wave_blocks; ++i)
            out += handed[i] && !finished(&blocks[i]);
        if (out == wave_blocks && wave->out_restart(device))
            return 0;
        paused = out < wave_blocks;
    }
    return 1;
}

/* The frames handed over and not played yet, a block at a time (the
   queue follows the device's clock with it). */
static unsigned wave_holding(void)
{
    unsigned frames = 0;
    for (unsigned i = 0; i < wave_blocks; ++i)
        if (handed[i] && !finished(&blocks[i]))
            frames += blocks[i].length / 4;
    return frames;
}

/* After a run that played, the blocks still out are waited for in their
   order; then the device gives back whatever it holds and is closed. The
   library stays loaded. */
static void wave_finish(int played)
{
    if (played && paused && wave->out_restart(device))
        played = 0;
    paused = 0;
    for (unsigned i = 0; played && i < wave_blocks; ++i)
        played = take_back((next + i) % wave_blocks);
    wave->out_reset(device);
    for (unsigned i = 0; i < wave_blocks; ++i)
        if (handed[i]) {
            wave->out_unprepare(device, &blocks[i], sizeof(blocks[i]));
            handed[i] = 0;
        }
    wave->out_close(device);
    device = NULL;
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

/* HALO2_PORT_SOUND_WINDOWS_LIBRARY names another library with the same
   calls to load in its place (the sound test's stand-in). */
const struct sound_sink *sound_windows_open(void)
{
    static const struct sound_host host = {"windows", wave_play, wave_finish, 0, wave_blocks * sound_host_period,
                                           wave_holding};
    unsigned channels = sound_output_channels();
    union {
        struct port_wave_format plain;
        unsigned char bytes[wave_extended_bytes];
    } shape;
    shape_format(&shape.plain, shape.bytes, channels);
    wave = port_host_wave_calls(getenv("HALO2_PORT_SOUND_WINDOWS_LIBRARY"));
    device = NULL;
    /* the output's whole set, and the pause and restart that hold a new
       device still; no notice (0) at the open */
    if (!wave || !wave->output || !wave->out_pause || !wave->out_restart ||
        wave->out_open(&device, PORT_WAVE_DEFAULT_DEVICE, &shape.plain, 0, 0, 0) || !device)
        return NULL;
    memset(handed, 0, sizeof(handed));
    next = 0;
    started = 0;
    if (!wave->out_pause(device)) {
        paused = 1;
        return sound_host_start(&host);
    }
    wave->out_close(device);
    device = NULL;
    return NULL;
}

#endif
