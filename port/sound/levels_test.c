/* Tests how levels change while a sound plays, including the level a
   placed sound sends to the rooms. Start at main to see how each mode
   runs. This is test.py's "gliding levels" test. test_levels.py works
   out every expected sample.

     levels_test levels MODE light|plain
     levels_test center

   MODE is voice, stream, rooms, loss, headroom, impulse or restart; each is described over
   its table or its function below. "light" selects the game's four-channel
   positional processing, with which the gains glide; "plain" leaves it out,
   and they step. "center" checks two routes by itself (mixed_center).

   The device is on the test clock, with the output and the channels that the
   environment names. One known mono sound plays while the game's kind of
   calls move its levels, with a commit and a work call for each frame of the
   game's. None of its samples is zero, so every channel of every frame shows
   the gain it was given.

   LEVELS gives the mode, then the number of starts for headroom, impulse
   and restart. Other modes report the work calls, total milliseconds and
   moves. For impulse and restart, START gives the start number, the frame
   at the seek or packet and the silent frames that follow. SPEAKERS gives
   the device's speaker configuration. In rooms mode, ROOM gives the effect
   and its delay in frames. DONE ends the output. It builds for Linux. */
#include "placed_voice_test.h"
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundDoWork, 0);
ENTRY(DirectSoundUseLightHRTF4Channel, 0);
ENTRY(IDirectSound_CreateSoundBuffer, 16);
ENTRY(IDirectSound_CreateSoundStream, 16);
ENTRY(IDirectSound_GetSpeakerConfig, 8);
ENTRY(IDirectSound_SetPosition, 20);
ENTRY(IDirectSound_SetOrientation, 32);
ENTRY(IDirectSound_CommitDeferredSettings, 4);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_SetMixBinVolumes, 8);
ENTRY(IDirectSoundBuffer_SetVolume, 8);
ENTRY(IDirectSoundBuffer_SetPosition, 20);
ENTRY(IDirectSoundBuffer_SetI3DL2Source, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_Pause, 8);
ENTRY(IDirectSoundBuffer_Lock, 32);
ENTRY(IDirectSoundBuffer_SetCurrentPosition, 8);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSoundStream_SetVolume, 8);
ENTRY(IDirectSoundStream_SetMixBins, 8);
ENTRY(IDirectSoundStream_SetMixBinVolumes, 8);
ENTRY(IDirectSoundStream_FlushEx, 16);
ENTRY(IDirectSound_Release, 4);

enum { rate = sound_output_rate, after_ms = 100, rooms_frames = rate / 10 };
enum { full = 0, silent = -10000 }; /* levels, in hundredths of a decibel */

/* All playback modes use 16-bit mono samples. */
static WAVEFORMATEX mono = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};

/* "voice" and "stream": each work call's milliseconds on the test clock, and
   the move made before it (0 for none, else a row of the levels below). The
   first move comes 40 ms after the sound's start, the next ones 40, 20, 60,
   5 and 5 ms apart, then three after 160, 80 and 600 ms at rest (work calls
   every 20 ms), then three more 40, 40 and 20 ms apart. */
#define REST {20, 0}
struct pace_step { unsigned short ms, move; };
static const struct pace_step pace[] = {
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
static const DWORD voice_bins[4] = {
    bin_direct_front_left, bin_direct_front_right, bin_direct_rear_left, bin_direct_rear_right
};
/* "stream": a stream on bin 11, the input of a voice's submix, which plays on
   bins 0 and 1 at full level. sound_driver_voice_new uses all six direct
   speaker bins. This is the
   stream's level to bin 11 (s_mixbin_settings::set_on_stream): to nothing and on
   its way back at once (moves 2 and 3, 5 and 6), and to nothing to stay (move 9;
   move 10 leaves it there) before it comes back. */
static const LONG stream_levels[pace_moves + 1] = {0, -300, -10000, -1500, -800, -10000, -400, -1200, -600,
                                                   -10000, -10000, -2000, 0};
enum { volume_row = 7, voice_volume = -600, relist_row = 10, relisted_bin = bin_center };

/* "rooms": a placed voice as the game makes its voices, at (0, 0, 2), whose
   sound of 0.1 s plays while the level of its bin 10 moves, the rooms' input.
   The first room gives back its early reflections together 0.15 s later and
   nothing else, so what the bin took is heard by itself, after the sound.
   These are the work calls (milliseconds, the move) and the level after each
   move: the first 20 ms after the sound's start, the next ones 20, 5 and 15 ms
   apart, then the reflection's time. */
static const struct pace_step room_pace[] = {
    REST, {20, 1}, {5, 2}, {15, 3}, {20, 4}, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
};
static const LONG room_levels[5] = {0, -600, -1500, -300, -900};
enum { room_steps = sizeof(room_pace) / sizeof(room_pace[0]), room_ms = 280, room_moves = 4 };

/* "loss": a placed voice at (0, 0, 2) that keeps playing while something comes
   between it and the listener. These are the work calls (milliseconds, the move)
   and the level of its highs at the start and after each move. They go down in
   two moves until none are left, come back whole in one, and go down again to
   come back 5 ms later. */
static const struct pace_step loss_pace[] = {
    REST, {20, 1}, {20, 2}, REST, {20, 3}, REST, {5, 4}, {20, 5}, REST, REST,
};
static const LONG highs[6] = {full, -1000, silent, full, -2000, full};
enum { loss_steps = sizeof(loss_pace) / sizeof(loss_pace[0]), loss_ms = 185, loss_moves = 5 };

static int16_t sound[pace_ms * (rate / 1000) + after_ms * (rate / 1000)];

/* "impulse": three starts of a curve (impulse_start) in the game's two impulse
   buffers. A sound effect can give the game a curve, which it plays as a sound,
   over and over, in one of these buffers. As in sound_driver_create_impulse_buffer,
   each buffer loops its own samples on bin 14, playing silence at no volume.
   The test uses 16-bit samples at 48,000 Hz. The game uses 8-bit samples at
   1,000 Hz. Each start must sound at
   its full level from the first frame after its volume is set:
   1. the first buffer, with no frame rendered between the calls;
   2. the second, with a millisecond between the seek and the volume, as the
      device's clock can render one there;
   3. the second again while it sounds, at -6 dB that it has arrived at: the
      game asks for the same curve again, by the seek and the volume alone.
   These are each buffer's samples, a second, silent until a start writes the
   curve, and the work after a start and before the third (milliseconds). */
enum { impulse_frames = rate, impulse_starts = 3, impulse_work_ms = 60, impulse_rest_ms = 600 };
static int16_t impulse_samples[2][impulse_frames];

/* "restart": one stream on the front speakers' bins 0 and 1. Another packet
   follows 5 ms after a level change, at the same device frame as the end
   or flush of the previous packet. In light mode the level is still gliding.
   In plain mode it changes at once. The next packet starts:
   1. after the flush that the game makes before a channel starts a sound
      (sound_driver_begin_frame, sound_driver_reset_channel);
   2. after a timed flush with no release;
   3. after a packet that ended there by itself.
   The first two start a sound, which has its own level from its first frame. In
   the third the same sound goes on, and in light mode so does its glide.
   These are the levels (a first sound's, the ones it moves to when it is cut
   off, a next sound's), the time from a sound's first frame to the move and from
   the move to the next packet, and the frames of the packet that ends there. */
static const LONG restart_levels[3][2] = {{0, -600}, {-1200, -300}, {-300, -1500}};
enum { restart_starts = 3, restart_work_ms = 60, restart_glide_ms = 5,
       restart_frames = (restart_work_ms + restart_glide_ms) * (rate / 1000) };

/* The pairs of a level call: each route's bin and its level in ROW. */
static void level_pairs(const LONG *row, const DWORD *bins, unsigned count, DSMIXBINVOLUMEPAIR *pairs)
{
    for (unsigned i = 0; i < count; ++i)
        pairs[i] = (DSMIXBINVOLUMEPAIR){bins[i], row[i]};
}

/* The same samples on the left from a buffer and on the right from a stream.
   Hear both as created, then with the game's zero headroom, then with a
   change to the volume and two different amounts of headroom. */
static int play_headroom(LPDIRECTSOUND device)
{
    DSMIXBINVOLUMEPAIR left = {bin_direct_front_left, 0}, right = {bin_direct_front_right, 0};
    DSMIXBINS buffer_bins = {1, &left}, stream_bins = {1, &right};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &mono, &buffer_bins, 0};
    DSSTREAMDESC stream_desc = {0, 1, &mono, NULL, NULL, 0};
    LPDIRECTSOUNDBUFFER b = NULL;
    LPDIRECTSOUNDSTREAM s = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (!b || IDirectSound_CreateSoundStream(device, &stream_desc, &s, NULL) != S_OK || !s)
        return 0;
    IDirectSoundStream_SetMixBins(s, &stream_bins);
    IDirectSoundBuffer_SetBufferData(b, sound, sizeof(sound));
    IDirectSoundBuffer_Play(b, 0, 0, 0);
    XMEDIAPACKET packet = {sound, sizeof(sound), NULL, NULL, NULL, NULL};
    if (test_stream_calls(s)->submit(s, &packet, NULL) != S_OK)
        return 0;
    test_advance(10);
    DirectSoundDoWork();
    IDirectSoundBuffer_SetHeadroom(b, 0);
    IDirectSoundStream_SetHeadroom(s, 0);
    test_advance(10);
    DirectSoundDoWork();
    IDirectSoundBuffer_SetVolume(b, -300);
    IDirectSoundStream_SetVolume(s, -300);
    IDirectSoundBuffer_SetHeadroom(b, 1);
    IDirectSoundStream_SetHeadroom(s, 900);
    test_advance(10);
    DirectSoundDoWork();
    IDirectSoundBuffer_Release(b);
    test_stream_calls(s)->release(s);
    return 1;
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
    IDirectSoundBuffer_SetHeadroom(b, 0);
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
    DSMIXBINVOLUMEPAIR submix_pairs[2] = {{bin_direct_front_left, 0}, {bin_direct_front_right, 0}};
    DSMIXBINS submix_list = {2, submix_pairs};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), DSBCAPS_FXIN2, 0, NULL, NULL, bin_first_input};
    LPDIRECTSOUNDBUFFER submix = NULL;
    if (IDirectSound_CreateSoundBuffer(device, &desc, &submix, NULL) != S_OK || !submix)
        return 0;
    IDirectSoundBuffer_SetMixBins(submix, &submix_list);
    IDirectSoundBuffer_Play(submix, 0, 0, 0);
    DSSTREAMDESC stream_desc = {0, 2, &mono, NULL, NULL, 0};
    LPDIRECTSOUNDSTREAM stream = NULL;
    if (IDirectSound_CreateSoundStream(device, &stream_desc, &stream, NULL) != S_OK || !stream)
        return 0;
    IDirectSoundStream_SetHeadroom(stream, 0);
    const struct stream_calls *calls = test_stream_calls(stream);
    DWORD bin = bin_first_input;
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
    DSMIXBINVOLUMEPAIR room_pair = {bin_rooms, 0};
    DSMIXBINS room_list = {1, &room_pair};
    LPDIRECTSOUNDBUFFER b = test_create_placed_voice(&mono, FLT_MAX);
    if (!b)
        return 0;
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

static int play_loss(LPDIRECTSOUND device)
{
    LPDIRECTSOUNDBUFFER b = test_create_placed_voice(&mono, FLT_MAX);
    if (!b)
        return 0;
    IDirectSoundBuffer_SetPosition(b, 0, 0, 2, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetBufferData(b, sound, sizeof(sound));
    for (unsigned step = 0; step < loss_steps; ++step) {
        unsigned move = loss_pace[step].move;
        if (move || !step) {
            DSI3DL2BUFFER between;
            memset(&between, 0, sizeof(between));
            between.Obstruction.lHFLevel = highs[move];
            IDirectSoundBuffer_SetI3DL2Source(b, &between, DS3D_DEFERRED);
        }
        IDirectSound_CommitDeferredSettings(device);
        if (!step)
            IDirectSoundBuffer_Play(b, 0, 0, 0);
        test_advance(loss_pace[step].ms);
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
        if (data)
            test_fill_level_samples(data, size / sizeof(int16_t));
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
        DSMIXBINVOLUMEPAIR pair = {bin_impulse, 0};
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

/* Build both front speaker routes in the caller's pair array. */
static DSMIXBINS restart_routes(const LONG *row, DSMIXBINVOLUMEPAIR *pairs)
{
    static const DWORD bins[] = {bin_direct_front_left, bin_direct_front_right};
    level_pairs(row, bins, 2, pairs);
    return (DSMIXBINS){2, pairs};
}

/* Submits the first FRAMES frames of the sound at the levels in ROW.
   Returns 1 if the stream accepts the packet. Prints START with NUMBER
   for every packet except the first, whose number is 0. */
static int restart_packet(LPDIRECTSOUNDSTREAM stream, const LONG *row, unsigned frames, unsigned number)
{
    static DWORD done_bytes[restart_starts + 1], status[restart_starts + 1];
    const struct stream_calls *calls = test_stream_calls(stream);
    XMEDIAPACKET packet = {sound, frames * sizeof(sound[0]), &done_bytes[number], &status[number], NULL, NULL};
    DSMIXBINVOLUMEPAIR pairs[2];
    DSMIXBINS list = restart_routes(row, pairs);
    IDirectSoundStream_SetMixBins(stream, &list);
    if (number)
        printf("START %u %lu 0\n", number, (unsigned long)test_mix_frame());
    return calls->submit(stream, &packet, NULL) == S_OK;
}

/* Changes the stream's levels to ROW after restart_work_ms of playback.
   Runs the device for restart_glide_ms more so the next packet arrives
   partway through the glide when gliding is on. */
static void restart_move(LPDIRECTSOUND device, LPDIRECTSOUNDSTREAM stream, const LONG *row)
{
    DSMIXBINVOLUMEPAIR pairs[2];
    work_every_20_ms(device, restart_work_ms);
    DSMIXBINS list = restart_routes(row, pairs);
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
    IDirectSoundStream_SetHeadroom(stream, 0);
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

/* "center" checks how the routing functions send two channels to the center
   and low-frequency bins 2 and 3 without opening a device. Returns 0 if
   both checks pass. A submix gives each bin the mean of its two channels,
   both at steady levels and while the levels glide. A stereo voice gives
   one channel to each bin in turn. */
static int mixed_center(void)
{
    enum { frames = sound_block_frames };
    struct sound_pair middle[frames] = {0}, rear[frames] = {0};
    struct sound_mix mix = {.center_low = middle, .rear = rear};
    struct voice_settings sends = {.routed = 1, .count = 2,
                                   .pairs = {{bin_center, 0}, {bin_low, 0}}, .levels = {1, 1}};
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
        fprintf(stderr, "Center and low-frequency routing differed on %u frames.\n", failures);
    return failures != 0;
}

struct play_mode {
    const char *name;
    int (*play)(LPDIRECTSOUND);
    const struct pace_step *pace;
    unsigned steps, ms, moves, starts;
};

/* Finds the player and its expected timing or start count. Returns NULL for an unknown mode. */
static const struct play_mode *find_mode(const char *name)
{
    static const struct play_mode modes[] = {
        {"headroom", play_headroom, .starts = 1},
        {"voice", play_voice, pace, pace_steps, pace_ms, pace_moves, 0},
        {"stream", play_stream, pace, pace_steps, pace_ms, pace_moves, 0},
        {"rooms", play_rooms, room_pace, room_steps, room_ms, room_moves, 0},
        {"loss", play_loss, loss_pace, loss_steps, loss_ms, loss_moves, 0},
        {"impulse", play_impulse, .starts = impulse_starts},
        {"restart", play_restart, .starts = restart_starts}
    };
    for (unsigned i = 0; i < sizeof(modes) / sizeof(modes[0]); ++i)
        if (!strcmp(name, modes[i].name))
            return &modes[i];
    return NULL;
}

/* Reports the starts or moves and returns zero if the pacing table disagrees with its totals. */
static int check_pace(const struct play_mode *mode)
{
    if (!mode->pace) {
        printf("LEVELS %s %u\n", mode->name, mode->starts);
        return 1;
    }
    unsigned ms = 0, moves = 0;
    for (unsigned step = 0; step < mode->steps; ++step) {
        ms += mode->pace[step].ms;
        moves += mode->pace[step].move != 0;
    }
    printf("LEVELS %s %u %u %u\n", mode->name, mode->steps, ms, moves);
    return ms == mode->ms && moves == mode->moves;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "center"))
        return mixed_center();
    const struct play_mode *mode = argc == 4 && !strcmp(argv[1], "levels") ? find_mode(argv[2]) : NULL;
    if (!mode || (strcmp(argv[3], "light") && strcmp(argv[3], "plain"))) {
        printf("usage: levels_test levels voice|stream|rooms|loss|headroom|impulse|restart light|plain\n");
        return 2;
    }
    if (!check_pace(mode)) {
        printf("FAIL the table\n");
        return 1;
    }
    test_fill_level_samples(sound, sizeof(sound) / sizeof(sound[0]));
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
    if (mode->play == play_rooms) {
        if (!test_load_reflection()) {
            printf("FAIL no room\n");
            return 1;
        }
        printf("ROOM %d %d\n", first_room_effect, test_room_delay);
    }
    IDirectSound_SetPosition(device, 0, 0, 0, DS3D_IMMEDIATE);
    IDirectSound_SetOrientation(device, 0, 0, 1, 0, 1, 0, DS3D_IMMEDIATE);
    /* the device runs for 0.1 s before the test, so the device's frame is
       not the voice's age */
    test_advance(100);
    DirectSoundDoWork();
    if (!mode->play(device)) {
        printf("FAIL no voice\n");
        return 1;
    }
    IDirectSound_Release(device);
    printf("DONE\n");
    fflush(stdout);
    return 0;
}
