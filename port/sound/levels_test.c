/* Tests how levels change while a sound plays, including the level a
   placed sound sends to the rooms. Start at main to see how each mode
   runs. This is test.py's "gliding levels" test. test_levels.py works
   out every expected sample.

     levels_test levels MODE light|plain
     levels_test centre

   MODE is voice, stream, rooms, impulse or restart; each is described over
   its table or its function below. "light" selects the game's four-channel
   positional processing, with which the gains glide; "plain" leaves it out,
   and they step. "centre" checks two routes by itself (mixed_centre).

   The device is on the test clock, with the output and the channels that the
   environment names. One known mono sound plays while the game's kind of
   calls move its levels, with a commit and a work call for each frame of the
   game's. None of its samples is zero, so every channel of every frame shows
   the gain it was given.

   It prints LEVELS (the mode, the work calls, their milliseconds and the
   moves; for impulse and restart the starts), START for each start (its number,
   the device's frame at the seek or the packet, the silent frames after it),
   SPEAKERS (the device's answer for its speakers), ROOM (for rooms: the effect
   and its delay in frames) and DONE. It builds for Linux. */
#include "checks.h"
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundCreateBuffer, 8);
ENTRY(DirectSoundDoWork, 0);
ENTRY(DirectSoundUseLightHRTF4Channel, 0);
ENTRY(IDirectSound_CreateSoundBuffer, 16);
ENTRY(IDirectSound_CreateSoundStream, 16);
ENTRY(IDirectSound_GetSpeakerConfig, 8);
ENTRY(IDirectSound_SetPosition, 20);
ENTRY(IDirectSound_SetOrientation, 32);
ENTRY(IDirectSound_CommitDeferredSettings, 4);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_SetMixBins, 8);
ENTRY(IDirectSoundBuffer_SetMixBinVolumes, 8);
ENTRY(IDirectSoundBuffer_SetVolume, 8);
ENTRY(IDirectSoundBuffer_SetPosition, 20);
ENTRY(IDirectSoundBuffer_SetMinDistance, 12);
ENTRY(IDirectSoundBuffer_SetMaxDistance, 12);
ENTRY(IDirectSoundBuffer_SetRolloffFactor, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_Pause, 8);
ENTRY(IDirectSoundBuffer_Lock, 32);
ENTRY(IDirectSoundBuffer_SetCurrentPosition, 8);
ENTRY(IDirectSoundBuffer_SetHeadroom, 8);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSoundStream_SetMixBins, 8);
ENTRY(IDirectSoundStream_SetMixBinVolumes, 8);
ENTRY(IDirectSoundStream_FlushEx, 16);
ENTRY(IDirectSound_Release, 4);

enum { rate = sound_output_rate, after_ms = 100, room_effect = 9, room_delay = 3 * rate / 20,
       rooms_frames = rate / 10 };
enum { full = 0, silent = -10000 }; /* levels, in hundredths of a decibel */

/* Every sound here: whole samples of 16 bits, one channel. */
static WAVEFORMATEX mono = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};

/* Sample I: none zero, at least 3000 from zero, the odd ones below it. */
static int16_t sample(unsigned i)
{
    int value = (int)(3000 + (i * 7919u) % 5000u);
    return (int16_t)(i % 2 ? -value : value);
}

/* "voice" and "stream": each work call's milliseconds on the test clock, and
   the move made before it (0 for none, else a row of the levels below). The
   first move comes 40 ms after the sound's start, the next ones 40, 20, 60,
   5 and 5 ms apart, then three after 160, 80 and 600 ms at rest (the game's
   pace, 20 ms), then three more 40, 40 and 20 ms apart. */
#define REST {20, 0}
static const struct { unsigned short ms, move; } pace[] = {
    REST, REST,
    {20, 1}, REST,
    {20, 2},
    {20, 3}, REST, REST,
    {5, 4},
    {5, 5},
    {20, 6}, REST, REST, REST, REST, REST, REST, REST,
    {20, 7}, REST, REST, REST,
    {20, 8}, REST, REST, REST,
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
    {20, 9}, REST,
    {20, 10}, REST,
    {20, 11}, {20, 12}, REST,
};
enum { pace_steps = sizeof(pace) / sizeof(pace[0]), pace_ms = 1150, pace_moves = 12 };

/* "voice": a voice that is not placed, on the front and the rear speakers'
   bins 0, 1, 4 and 5. These are its routes' levels at the start and after each
   move, which mostly sets the levels alone (s_mixbin_settings::set_on_buffer).
   Row 7 sets the voice's own volume in place of them, and row 10 gives the
   whole list again, with bin 2 in place of bin 5. */
static const LONG levels[pace_moves + 1][4] = {
    {0, -600, -1200, -10000},   /* the fourth route at nothing */
    {-300, -600, -1200, -10000},
    {-300, -900, -1500, -2000}, /* the fourth up from nothing */
    {-1000, -900, -1500, -2000},
    {-1000, 0, -1500, -10000},  /* the fourth to nothing */
    {-200, -300, -400, -10000},
    {-200, -300, -400, -500},
    {-200, -300, -400, -500},   /* the voice's volume */
    {-700, -100, -400, -500},
    {-700, -100, -900, -500},
    {-400, -100, -900, -1300},  /* the fourth route given bin 2, at another level */
    {-700, -2500, -900, -500},
    {0, 0, 0, 0},
};
static const DWORD voice_bins[4] = {0, 1, 4, 5};
/* "stream": a stream on bin 11, the input of a voice's submix, which plays on
   bins 0 and 1 at full level as sound_driver_voice_new makes it. This is the
   stream's level to bin 11 (s_mixbin_settings::set_on_stream): to nothing and on
   its way back at once (moves 2 and 3, 5 and 6), and to nothing to stay (move 9;
   move 10 leaves it there) before it comes back. */
static const LONG stream_levels[pace_moves + 1] = {0, -300, -10000, -1500, -800, -10000, -400, -1200, -600,
                                                   -10000, -10000, -2000, 0};
enum { volume_row = 7, voice_volume = -600, relist_row = 10, relisted_bin = 2 };

/* "rooms": a placed voice as the game makes its voices, at (0, 0, 2), whose
   sound of 0.1 s plays while the level of its bin 10 moves, the rooms' input.
   The first room gives back one reflection at full level 0.15 s later and
   nothing else, so what the bin took is heard by itself, after the sound.
   These are the work calls (milliseconds, the move) and the level after each
   move: the first 20 ms after the sound's start, the next ones 20, 5 and 15 ms
   apart, then the reflection's time. */
static const struct { unsigned short ms, move; } room_pace[] = {
    REST, {20, 1}, {5, 2}, {15, 3}, {20, 4}, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
};
static const LONG room_levels[5] = {0, -600, -1500, -300, -900};
enum { room_steps = sizeof(room_pace) / sizeof(room_pace[0]), room_ms = 280, room_moves = 4 };

static int16_t sound[pace_ms * (rate / 1000) + after_ms * (rate / 1000)];

/* "impulse": the game's two impulse buffers as its start-up makes them
   (sound_driver_create_impulse_buffer: a looping buffer of its own samples on
   bin 14, playing silence at no volume), and three starts of a curve
   (impulse_start). Each must sound at its full level from its first frame that
   has one:
   1. the first buffer, with no frame rendered between the calls;
   2. the second, with a millisecond between the seek and the volume, as the
      device's clock can render one there;
   3. the second again while it sounds, at -6 dB that it has arrived at: the
      game asks for the same curve again, by the seek and the volume alone.
   These are each buffer's samples, a second, silent until a start writes the
   curve, and the work after a start and before the third (milliseconds). */
enum { impulse_frames = rate, impulse_starts = 3, impulse_work_ms = 60, impulse_rest_ms = 600 };
static int16_t impulse_samples[2][impulse_frames];

/* "restart": one stream on the front speakers' bins 0 and 1. Its level is
   5 ms into a glide when, at the same frame of the device, another packet
   follows:
   1. after the flush that the game makes before a channel starts a sound
      (sound_driver_begin_frame, sound_driver_reset_channel);
   2. after a timed flush with no release;
   3. after a packet that ended there by itself.
   The first two start a sound, which has its own level from its first frame. In
   the third the same sound goes on, and so does its glide.
   These are the levels (a first sound's, the ones it moves to when it is cut
   off, a next sound's), the time from a sound's first frame to the move and from
   the move to the next packet, and the frames of the packet that ends there. */
static const LONG restart_levels[3][2] = {{0, -600}, {-1200, -300}, {-300, -1500}};
enum { restart_starts = 3, restart_work_ms = 60, restart_glide_ms = 5,
       restart_frames = (restart_work_ms + restart_glide_ms) * (rate / 1000) };

/* Sets up one reflection of the room's input at full level after
   room_delay frames. Returns 1 if the effects image loads and the
   test sends the room settings to the device. */
static int room_on(void)
{
    if (!test_load_effects(room_effect))
        return 0;
    test_set_room(room_effect, &(const port_dsi3dl2reverb){
        .flDecayTime = 1, .flDecayHFRatio = 1, .flReflectionsDelay = (float)room_delay / rate, .lReverb = -10000,
        .flHFReference = 5000});
    return 1;
}

/* The pairs of a level call: each route's bin and its level in ROW. */
static void level_pairs(const LONG *row, const DWORD *bins, unsigned count, DSMIXBINVOLUMEPAIR *pairs)
{
    for (unsigned i = 0; i < count; ++i)
        pairs[i] = (DSMIXBINVOLUMEPAIR){bins[i], row[i]};
}

static int play_voice(LPDIRECTSOUND device)
{
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &mono, NULL, 0};
    DWORD bins[4];
    memcpy(bins, voice_bins, sizeof(bins));
    DSMIXBINVOLUMEPAIR pairs[4];
    DSMIXBINS list = {4, pairs};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (!b)
        return 0;
    level_pairs(levels[0], bins, 4, pairs);
    IDirectSoundBuffer_SetMixBins(b, &list);
    IDirectSoundBuffer_SetBufferData(b, sound, sizeof(sound));
    for (unsigned step = 0; step < pace_steps; ++step) {
        unsigned move = pace[step].move;
        if (move == volume_row) {
            IDirectSoundBuffer_SetVolume(b, voice_volume);
        } else if (move == relist_row) {
            bins[3] = relisted_bin;
            level_pairs(levels[move], bins, 4, pairs);
            IDirectSoundBuffer_SetMixBins(b, &list);
        } else if (move) {
            level_pairs(levels[move], bins, 4, pairs);
            IDirectSoundBuffer_SetMixBinVolumes(b, &list);
        }
        IDirectSound_CommitDeferredSettings(device);
        if (!step)
            IDirectSoundBuffer_Play(b, 0, 0, 0);
        test_advance(pace[step].ms);
        DirectSoundDoWork();
    }
    IDirectSoundBuffer_Release(b);
    return 1;
}

static int play_stream(LPDIRECTSOUND device)
{
    DSMIXBINVOLUMEPAIR submix_pairs[2] = {{0, 0}, {1, 0}};
    DSMIXBINS submix_list = {2, submix_pairs};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), DSBCAPS_FXIN2, 0, NULL, NULL, 11};
    LPDIRECTSOUNDBUFFER submix = NULL;
    if (IDirectSound_CreateSoundBuffer(device, &desc, &submix, NULL) != S_OK || !submix)
        return 0;
    IDirectSoundBuffer_SetMixBins(submix, &submix_list);
    IDirectSoundBuffer_Play(submix, 0, 0, 0);
    DSSTREAMDESC stream_desc = {0, 2, &mono, NULL, NULL, 0};
    LPDIRECTSOUNDSTREAM stream = NULL;
    if (IDirectSound_CreateSoundStream(device, &stream_desc, &stream, NULL) != S_OK || !stream)
        return 0;
    const struct stream_calls *calls = test_stream_calls(stream);
    DWORD bin = 11;
    DSMIXBINVOLUMEPAIR pair;
    DSMIXBINS list = {1, &pair};
    level_pairs(&stream_levels[0], &bin, 1, &pair);
    IDirectSoundStream_SetMixBins(stream, &list);
    static DWORD done_bytes, status;
    XMEDIAPACKET packet = {sound, sizeof(sound), &done_bytes, &status, NULL, NULL};
    for (unsigned step = 0; step < pace_steps; ++step) {
        unsigned move = pace[step].move;
        if (move) {
            level_pairs(&stream_levels[move], &bin, 1, &pair);
            IDirectSoundStream_SetMixBinVolumes(stream, &list);
        }
        IDirectSound_CommitDeferredSettings(device);
        if (!step && calls->submit(stream, &packet, NULL) != S_OK)
            return 0;
        test_advance(pace[step].ms);
        DirectSoundDoWork();
    }
    calls->release(stream);
    IDirectSoundBuffer_Release(submix);
    return 1;
}

static int play_rooms(LPDIRECTSOUND device)
{
    DSMIXBINVOLUMEPAIR pairs[5] = {{6, 0}, {8, 0}, {7, 0}, {9, 0}, {10, 0}};
    DSMIXBINS list = {5, pairs};
    DSMIXBINVOLUMEPAIR room_pair = {10, 0};
    DSMIXBINS room_list = {1, &room_pair};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), DSBCAPS_CTRL3D, 0, &mono, NULL, 0};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (!b)
        return 0;
    IDirectSoundBuffer_SetMixBins(b, &list);
    IDirectSoundBuffer_SetMaxDistance(b, FLT_MAX, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetMinDistance(b, FLT_MAX, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetRolloffFactor(b, 0, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetPosition(b, 0, 0, 2, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetBufferData(b, sound, rooms_frames * sizeof(sound[0]));
    for (unsigned step = 0; step < room_steps; ++step) {
        unsigned move = room_pace[step].move;
        if (move) {
            room_pair.lVolume = room_levels[move];
            IDirectSoundBuffer_SetMixBinVolumes(b, &room_list);
        }
        IDirectSound_CommitDeferredSettings(device);
        if (!step)
            IDirectSoundBuffer_Play(b, 0, 0, 0);
        test_advance(room_pace[step].ms);
        DirectSoundDoWork();
    }
    IDirectSoundBuffer_Release(b);
    return 1;
}

/* The game's work for MS milliseconds, a commit and a work call every 20. */
static void work_every_20_ms(LPDIRECTSOUND device, unsigned ms)
{
    for (unsigned done = 0; done < ms; done += 20) {
        IDirectSound_CommitDeferredSettings(device);
        test_advance(20);
        DirectSoundDoWork();
    }
}

/* A start of the curve in B as sound_driver_trigger_impulse makes it: the seek to
   the first byte and full volume, with GAP_MS between the two. With REWRITE the
   curve is a new one, written first: the pause, the samples through the lock,
   the resume. Prints START. */
static void impulse_start(LPDIRECTSOUNDBUFFER b, unsigned number, int rewrite, unsigned gap_ms)
{
    if (rewrite) {
        IDirectSoundBuffer_Pause(b, DSBPAUSE_PAUSE);
        void *data = NULL;
        DWORD size = 0;
        IDirectSoundBuffer_Lock(b, 0, sizeof(impulse_samples[0]), &data, &size, NULL, NULL, 0);
        for (DWORD i = 0; data && i < size / sizeof(int16_t); ++i)
            ((int16_t *)data)[i] = sample(i);
        IDirectSoundBuffer_Pause(b, DSBPAUSE_RESUME);
    }
    IDirectSoundBuffer_SetCurrentPosition(b, 0);
    printf("START %u %lu %u\n", number, (unsigned long)test_mix_frame(), gap_ms * (rate / 1000));
    test_advance(gap_ms);
    IDirectSoundBuffer_SetVolume(b, full);
}

static int play_impulse(LPDIRECTSOUND device)
{
    LPDIRECTSOUNDBUFFER b[2] = {NULL, NULL};
    for (unsigned i = 0; i < 2; ++i) {
        DSMIXBINVOLUMEPAIR pair = {14, 0};
        DSMIXBINS bins = {1, &pair};
        DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &mono, &bins, 0};
        DirectSoundCreateBuffer(&desc, &b[i]);
        if (!b[i])
            return 0;
        IDirectSoundBuffer_SetBufferData(b[i], impulse_samples[i], sizeof(impulse_samples[i]));
        IDirectSoundBuffer_SetHeadroom(b[i], 0);
        IDirectSoundBuffer_SetVolume(b[i], silent);
        IDirectSoundBuffer_Play(b[i], 0, 0, play_looping);
    }
    work_every_20_ms(device, 100);
    impulse_start(b[0], 1, 1, 0);
    work_every_20_ms(device, impulse_work_ms);
    IDirectSoundBuffer_Pause(b[0], DSBPAUSE_PAUSE);
    impulse_start(b[1], 2, 1, 1);
    work_every_20_ms(device, impulse_work_ms);
    IDirectSoundBuffer_SetVolume(b[1], -600);
    work_every_20_ms(device, impulse_rest_ms);
    impulse_start(b[1], 3, 0, 0);
    work_every_20_ms(device, impulse_work_ms);
    IDirectSoundBuffer_Release(b[0]);
    IDirectSoundBuffer_Release(b[1]);
    return 1;
}

/* Submits the first FRAMES frames of the sound at the levels in ROW.
   Returns 1 if the stream accepts the packet. Prints START with NUMBER
   for every packet except the first, whose number is 0. */
static int restart_packet(LPDIRECTSOUNDSTREAM stream, const LONG *row, unsigned frames, unsigned number)
{
    static DWORD done_bytes[restart_starts + 1], status[restart_starts + 1];
    const struct stream_calls *calls = test_stream_calls(stream);
    XMEDIAPACKET packet = {sound, frames * sizeof(sound[0]), &done_bytes[number], &status[number], NULL, NULL};
    DWORD bins[2] = {0, 1};
    DSMIXBINVOLUMEPAIR pairs[2];
    DSMIXBINS list = {2, pairs};
    level_pairs(row, bins, 2, pairs);
    IDirectSoundStream_SetMixBins(stream, &list);
    if (number)
        printf("START %u %lu 0\n", number, (unsigned long)test_mix_frame());
    return calls->submit(stream, &packet, NULL) == S_OK;
}

/* The game's work for a sound's first restart_work_ms, then its levels
   moved to ROW and restart_glide_ms of that glide. */
static void restart_move(LPDIRECTSOUND device, LPDIRECTSOUNDSTREAM stream, const LONG *row)
{
    DWORD bins[2] = {0, 1};
    DSMIXBINVOLUMEPAIR pairs[2];
    DSMIXBINS list = {2, pairs};
    work_every_20_ms(device, restart_work_ms);
    level_pairs(row, bins, 2, pairs);
    IDirectSoundStream_SetMixBinVolumes(stream, &list);
    IDirectSound_CommitDeferredSettings(device);
    test_advance(restart_glide_ms);
    DirectSoundDoWork();
}

static int play_restart(LPDIRECTSOUND device)
{
    DSSTREAMDESC desc = {0, 2, &mono, NULL, NULL, 0};
    LPDIRECTSOUNDSTREAM stream = NULL;
    if (IDirectSound_CreateSoundStream(device, &desc, &stream, NULL) != S_OK || !stream)
        return 0;
    const struct stream_calls *calls = test_stream_calls(stream);
    const unsigned whole = sizeof(sound) / sizeof(sound[0]);
    int played = restart_packet(stream, restart_levels[0], whole, 0);
    restart_move(device, stream, restart_levels[1]);
    calls->flush(stream);
    played &= restart_packet(stream, restart_levels[2], whole, 1);
    restart_move(device, stream, restart_levels[1]);
    IDirectSoundStream_FlushEx(stream, 0, DSSTREAMFLUSHEX_ASYNC);
    played &= restart_packet(stream, restart_levels[0], restart_frames, 2);
    restart_move(device, stream, restart_levels[1]);
    played &= restart_packet(stream, restart_levels[1], whole, 3);
    work_every_20_ms(device, restart_work_ms);
    calls->release(stream);
    return played;
}

/* "centre" checks how the routing functions send two channels to the center
   and low-frequency bins 2 and 3 without opening a device. Returns 0 if
   both checks pass. A submix gives each bin the mean of its two channels,
   both at steady levels and while the levels glide. A stereo voice gives
   one channel to each bin in turn. */
static int mixed_centre(void)
{
    enum { frames = sound_block_frames };
    struct sound_pair middle[frames] = {0}, rear[frames] = {0};
    struct sound_mix mix = {.centre_low = middle, .rear = rear};
    struct voice_settings sends = {.routed = 1, .count = 2, .pairs = {{2, 0}, {3, 0}}, .levels = {1, 1}};
    const struct sound_pair samples[] = {{2400, -800}, {-2400, 800}, {1600, -1600}, {0, 3200}};
    sound_device.buffers = calloc(1, sizeof *sound_device.buffers);
    if (!sound_device.buffers)
        return 1;
    sound_device.places_and_glides = 1;
    sound_device.buffers->voice = sends;
    unsigned failures = 0;
    /* Render one steady block, then change both sends and split the glide into two calls. */
    const unsigned blocks[] = {frames, frames / 4, 3 * frames / 4};
    for (unsigned block = 0; block < 3; ++block) {
        if (block == 1) {
            sound_device.buffers->voice.levels[0] = 0.5;
            sound_device.buffers->voice.levels[1] = 0.25;
        }
        unsigned count = blocks[block];
        struct sound_bus *bus = &sound_device.buffers->bus;
        bus->pending = 1;
        for (unsigned i = 0; i < count; ++i) {
            bus->samples[i] = samples[i % 4];
            middle[i] = (struct sound_pair){0, 0};
        }
        sound_bus_mix(&mix, count);
        for (unsigned i = 0; i < count; ++i) {
            struct sound_pair input = samples[i % 4];
            double mean = (input.left + input.right) * 0.5;
            double progress = block ? (double)(sound_device.frame - frames + i + 1) / frames : 0;
            failures += middle[i].left != mean * (1 - 0.5 * progress) ||
                        middle[i].right != mean * (1 - 0.75 * progress) ||
                        mix.dry[i].left || mix.dry[i].right || rear[i].left || rear[i].right;
        }
        sound_device.frame += count;
    }
    free(sound_device.buffers);
    sound_device.buffers = NULL;

    /* A stereo voice assigns one input channel to each successive send. */
    memset(middle, 0, sizeof middle);
    sound_route(&mix, &sends, 2, NULL, samples, 4);
    for (unsigned i = 0; i < 4; ++i)
        failures += middle[i].left != samples[i].left || middle[i].right != samples[i].right;
    if (failures)
        fprintf(stderr, "Centre and low-frequency routing differed on %u frames.\n", failures);
    return failures != 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "centre"))
        return mixed_centre();
    if (argc != 4 || strcmp(argv[1], "levels") ||
        (strcmp(argv[2], "voice") && strcmp(argv[2], "stream") && strcmp(argv[2], "rooms") &&
         strcmp(argv[2], "impulse") && strcmp(argv[2], "restart")) ||
        (strcmp(argv[3], "light") && strcmp(argv[3], "plain"))) {
        printf("usage: levels_test levels voice|stream|rooms|impulse|restart light|plain\n");
        return 2;
    }
    const char *mode = argv[2];
    int rooms = !strcmp(mode, "rooms"), impulse = !strcmp(mode, "impulse"), restart = !strcmp(mode, "restart");
    unsigned steps = rooms ? room_steps : pace_steps, ms = 0, moves = 0;
    for (unsigned step = 0; step < steps; ++step) {
        ms += rooms ? room_pace[step].ms : pace[step].ms;
        moves += (rooms ? room_pace[step].move : pace[step].move) != 0;
    }
    if (impulse)
        printf("LEVELS impulse %u\n", (unsigned)impulse_starts);
    else if (restart)
        printf("LEVELS restart %u\n", (unsigned)restart_starts);
    else
        printf("LEVELS %s %u %u %u\n", mode, steps, ms, moves);
    if (ms != (rooms ? room_ms : pace_ms) || moves != (rooms ? room_moves : pace_moves)) {
        printf("FAIL the table\n");
        return 1;
    }
    for (unsigned i = 0; i < sizeof(sound) / sizeof(sound[0]); ++i)
        sound[i] = sample(i);
    test_clock(0);
    LPDIRECTSOUND device = NULL;
    if (DirectSoundCreate(NULL, &device, NULL) != S_OK || !device) {
        printf("FAIL no device\n");
        return 1;
    }
    if (!strcmp(argv[3], "light"))
        DirectSoundUseLightHRTF4Channel();
    DWORD config = 0xffffffff;
    HRESULT answer = IDirectSound_GetSpeakerConfig(device, &config);
    printf("SPEAKERS %ld %lu\n", (long)answer, (unsigned long)config);
    if (rooms) {
        if (!room_on()) {
            printf("FAIL no room\n");
            return 1;
        }
        printf("ROOM %d %d\n", room_effect, room_delay);
    }
    IDirectSound_SetPosition(device, 0, 0, 0, DS3D_IMMEDIATE);
    IDirectSound_SetOrientation(device, 0, 0, 1, 0, 1, 0, DS3D_IMMEDIATE);
    /* the device runs for 0.1 s before the test, so the device's frame is
       not the voice's age */
    test_advance(100);
    DirectSoundDoWork();
    int played = rooms ? play_rooms(device) : impulse ? play_impulse(device) :
                 restart ? play_restart(device) :
                 !strcmp(mode, "voice") ? play_voice(device) : play_stream(device);
    if (!played) {
        printf("FAIL no voice\n");
        return 1;
    }
    IDirectSound_Release(device);
    printf("DONE\n");
    fflush(stdout);
    return 0;
}
