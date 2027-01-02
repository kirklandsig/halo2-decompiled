/* Play 32 loops and 16 streams for one second on the test clock.
   test_same_samples.py checks that the mixer's shortcuts leave every
   sample unchanged by comparing the recordings from these two runs.

   busy_test count   Mix as in the game and print block sizes by caller and kind of work.
   busy_test plain   Resample one frame at a time and send even silent loops
                     through an open filter so the mixer cannot skip them. */
#include "placed_voice_test.h"
#include "sample_filters_test.h"
#include <stdio.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundDoWork, 0);
ENTRY(DirectSoundUseLightHRTF4Channel, 0);
ENTRY(IDirectSound_CreateSoundStream, 16);
ENTRY(IDirectSound_CommitDeferredSettings, 4);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_SetFilter, 8);
ENTRY(IDirectSoundBuffer_SetPosition, 20);
ENTRY(IDirectSoundBuffer_SetVolume, 8);
ENTRY(IDirectSoundStream_SetEG, 8);
ENTRY(IDirectSoundStream_SetFilter, 8);
ENTRY(IDirectSoundStream_SetLFO, 8);
ENTRY(IDirectSoundStream_SetVolume, 8);
ENTRY(IDirectSound_Release, 4);

enum counter { clock_tick, work, volume, commit, loop_span, packet_span, dry, filtered, four_corners, counters };
static enum counter caller;
static int plain;
static struct {
    unsigned blocks, frames, size[5];
} totals[counters];

static void count(enum counter where, unsigned frames)
{
    if (plain || !frames)
        return;
    ++totals[where].blocks;
    totals[where].frames += frames;
    ++totals[where].size[frames < 32 ? 0 : frames < 64 ? 1 : frames < 128 ? 2 : frames < 256 ? 3 : 4];
}

static void report(void)
{
    static const char *const names[] = {"tick", "work", "volume", "commit", "loops", "packets", "dry", "filter", "corners"};
    printf("BLOCKS caller calls frames 1-31 32-63 64-127 128-255 256\n");
    for (unsigned i = 0; i < counters; ++i) {
        printf("BLOCKS %s %u %u", names[i], totals[i].blocks, totals[i].frames);
        for (unsigned j = 0; j < 5; ++j)
            printf(" %u", totals[i].size[j]);
        printf("\n");
    }
}

__typeof__(sound_output_write) __real_sound_output_write;
void __wrap_sound_output_write(const int16_t *samples, unsigned frames)
{
    count(caller, frames);
    __real_sound_output_write(samples, frames);
}

__typeof__(sound_mix_span) __real_sound_mix_span;
/* Resample a loop or packet one frame at a time in plain mode.
   In count mode, read the whole block in one call and tally its size.
   Return the number of output frames. Only loops have next == span,
   so only loops wrap the phase at the end of the span. */
unsigned __wrap_sound_mix_span(const struct sound_format *format, struct sound_player *player,
                               const struct sound_span *span, const struct sound_span *next,
                               struct sound_pair *samples, unsigned frames)
{
    if (plain) {
        uint64_t end = span->frames * frame_unit;
        unsigned i = 0;
        while (i < frames && player->phase < end) {
            __real_sound_mix_span(format, player, span, next, samples ? samples + i : NULL, 1);
            if (next == span)
                player->phase %= end;
            ++i;
        }
        return i;
    }
    unsigned used = __real_sound_mix_span(format, player, span, next, samples, frames);
    count(span == next ? loop_span : packet_span, used);
    return used;
}

__typeof__(sound_filter_apply) __real_sound_filter_apply;
void __wrap_sound_filter_apply(struct sound_filter *filter, const DSFILTERDESC *desc, unsigned channels,
                               double shift, struct sound_pair *samples, unsigned frames)
{
    __real_sound_filter_apply(filter, desc, channels, shift, samples, frames);
    count(filter->stages ? filtered : dry, frames);
}

/* In this stereo scene only a placed buffer sends two gains per side. */
__typeof__(sound_sum_add_sides) __real_sound_sum_add_sides;
void __wrap_sound_sum_add_sides(struct sound_pair *sum, const struct sound_pair *in, unsigned frames,
                                struct side_gain pass[][2], unsigned passes)
{
    if (passes == 2)
        count(four_corners, frames);
    __real_sound_sum_add_sides(sum, in, frames, pass, passes);
}

enum { buffers = 32, streams = 16, packet_frames = 2048, level = -2200 };
static int16_t sound[packet_frames];
static LPDIRECTSOUNDBUFFER loop[buffers];

static int start_loop(unsigned i, WAVEFORMATEX *wave)
{
    loop[i] = test_create_placed_voice(wave, FLT_MAX);
    if (!loop[i])
        return 0;
    /* The first eight loops fit several times in a 256-frame block. The others exceed a block. */
    unsigned length = i < 8 ? 17 + 2 * i : 257 + 13 * i;
    IDirectSoundBuffer_SetBufferData(loop[i], sound + i, length * sizeof(*sound));
    IDirectSoundBuffer_SetPosition(loop[i], (int)(i % 7) - 3, 1, 2, DS3D_IMMEDIATE);
    /* Like the game's impulse buffers, four start at silence. Two become audible later. */
    IDirectSoundBuffer_SetVolume(loop[i], i < 4 ? sound_silent : level);
    if (i >= 4 && i % 3 == 0)
        IDirectSoundBuffer_SetFilter(loop[i], &wall);
    else if (plain)
        IDirectSoundBuffer_SetFilter(loop[i], &open_filter);
    IDirectSoundBuffer_Play(loop[i], 0, 0, play_looping);
    return 1;
}

/* A callback makes the mixer end a block at the packet boundary during a work call. */
static void WINAPI completed(void *context, void *packet, DWORD status)
{
    (void)context;
    (void)packet;
    (void)status;
}

static int start_stream(LPDIRECTSOUND device, unsigned i, WAVEFORMATEX *wave)
{
    LPDIRECTSOUNDSTREAM s;
    DSSTREAMDESC desc = {.dwMaxAttachedPackets = 48, .lpwfxFormat = wave, .lpfnCallback = completed};
    if (IDirectSound_CreateSoundStream(device, &desc, &s, NULL) != S_OK)
        return 0;
    IDirectSoundStream_SetHeadroom(s, 0);
    IDirectSoundStream_SetVolume(s, level);
    IDirectSoundStream_SetEG(s, &(DSENVELOPEDESC){.dwEG = DSEG_AMPLITUDE, .dwMode = DSEG_MODE_ATTACK,
                                                .dwAttack = i + 1, .dwSustain = 255});
    if (i % 2)
        IDirectSoundStream_SetFilter(s, &wall);
    if (i < 8)
        IDirectSoundStream_SetLFO(s, &(DSLFODESC){.dwDelta = 157 + i, .lAmplitudeModulation = 40});
    if (!i)
        IDirectSoundStream_SetLFO(s, &(DSLFODESC){.dwLFO = 1, .dwDelta = 71, .lPitchModulation = 8});
    for (unsigned j = 0; j < desc.dwMaxAttachedPackets; ++j) {
        unsigned length = packet_frames - (i * 73 + j * 31) % 512;
        XMEDIAPACKET p = {sound, length * sizeof(*sound), NULL, NULL, NULL, NULL};
        if (test_stream_calls(s)->submit(s, &p, NULL) != S_OK)
            return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    plain = argc == 2 && !strcmp(argv[1], "plain");
    if (!plain && (argc != 2 || strcmp(argv[1], "count")))
        return 2;
    test_clock(0);
    LPDIRECTSOUND device;
    if (DirectSoundCreate(NULL, &device, NULL) != S_OK || !test_load_reflection())
        return 1;
    DirectSoundUseLightHRTF4Channel();
    test_fill_level_samples(sound, packet_frames);
    for (unsigned i = 0; i < buffers + streams; ++i) {
        unsigned rate = 22050 + i * 700;
        WAVEFORMATEX wave = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
        if (!(i < buffers ? start_loop(i, &wave) : start_stream(device, i - buffers, &wave)))
            return 1;
    }

    /* Mix 1600 sound frames per picture at 30 Hz. After three 10 ms ticks,
       call DirectSoundDoWork 57 frames before the end of the picture,
       change the volume 15 frames before it and commit at the end. */
    enum { pictures_per_second = 30, frames_per_picture = sound_output_rate / pictures_per_second };
    for (unsigned picture = 0; picture < pictures_per_second; ++picture) {
        unsigned end = (picture + 1) * frames_per_picture;
        caller = clock_tick;
        for (unsigned tick = 0; tick < 3; ++tick) {
            test_advance(10);
            sound_lock_and_mix();
            sound_unlock();
        }
        caller = work;
        test_at_frame(end - 57);
        DirectSoundDoWork();
        caller = volume;
        test_at_frame(end - 15);
        IDirectSoundBuffer_SetVolume(loop[picture % 2], picture % 4 < 2 ? level : sound_silent);
        caller = commit;
        test_at_frame(end);
        IDirectSound_CommitDeferredSettings(device);
    }
    IDirectSound_Release(device);
    if (!plain)
        report();
    printf("DONE\n");
    return 0;
}
