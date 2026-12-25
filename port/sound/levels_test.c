/* The gains the game moves on routes that are not a placed voice's four
   positional ones, for test.py: "levels MODE light|plain" makes the device
   on the test clock with the output and the channels the environment
   names, selects the game's light four-channel positional processing for
   "light" (not for "plain"), and plays one known mono sound while the game's
   kind of calls move its levels, at an uneven pace (the table below), with
   the device's commit call made before every work call as the game makes
   it every frame. MODE:
   - "voice": a voice that is not 3D, routed to the speaker bins 0, 1, 4 and
     5, whose bins' levels move (s_mixbin_settings::set_on_buffer's calls:
     the levels alone, each one a route's), one of them to nothing and back,
     then the voice's own volume, then one route given another bin (the whole
     list again);
   - "stream": a stream routed to bin 11, the input of a voice's submix
     (a mix-in buffer that routes bins 0 and 1 at full level, as
     sound_driver_voice_new makes its voices), whose level to bin 11 moves
     (s_mixbin_settings::set_on_stream's calls), to nothing and back too;
   - "rooms": a 3D voice as the game makes its voices (bins 6, 8, 7, 9 and
     10 at full level, no distance loss) at (0, 0, 2), with the first of the
     device's rooms programmed as one reflection at full level 0.15 s after
     its input and nothing else, playing a sound of 0.1 s while the level
     of its bin 10, the rooms' input, moves: the room gives back what the
     rooms' bin took by itself, after the sound.
   - "impulse": the game's two impulse buffers as its start-up makes them
     (sound_driver_create_impulse_buffer: a looping buffer of its own samples routed to bin
     14 at full level, playing silence at no volume) and three starts of a
     curve as sound_driver_trigger_impulse makes them (paused, rewritten through the
     lock, resumed, sought to its first byte, given full volume): the first
     buffer's with no frame rendered between the calls, the second's with
     a millisecond between the seek and the volume (rendered silent, as the
     device's clock or a call can render there), and the second's again,
     sounding, after its volume went to -6 dB and arrived there (the game's
     call for the same curve again: the seek and the volume alone). Each
     start must sound at its full level from its first frame with a level.
   - "restart": one stream on the speaker bins 0 and 1, its packets each
     the known sound from its first sample, and each time a level's glide
     5 ms on its way when a packet follows at the same device frame: after
     the flush the game makes before a channel starts a sound
     (sound_driver_begin_frame, sound_driver_reset_channel), after a timed flush with no
     release, both with new levels (a start: its own level from its first
     frame), and after a packet that ended by itself there (the same
     sound's next packet: the glide goes on).
   Every sample of the sound is known and none is zero, so each channel of
   each frame can be checked against the device's gains. It prints LEVELS
   (the mode, the work calls, their milliseconds and the moves; for
   "impulse" and "restart" the starts), START for each start (its number,
   the device's frame at the seek or the packet, the silent frames after
   it), SPEAKERS (the device's speaker answer), ROOM (the effect and the
   delay in frames) for "rooms", and DONE. It builds for Linux. */
#define _GNU_SOURCE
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
ENTRY(XAudioDownloadEffectsImage, 16);
ENTRY(XAudioSetEffectData, 12);

/* The stream's calls, in the slots the game's compiled callers use. */
struct stream_calls {
    void *unused0;
    void (METHOD *release)(LPDIRECTSOUNDSTREAM);
    void *unused2;
    HRESULT (METHOD *status)(LPDIRECTSOUNDSTREAM, DWORD *);
    HRESULT (METHOD *submit)(LPDIRECTSOUNDSTREAM, XMEDIAPACKET *, XMEDIAPACKET *);
    void (METHOD *discontinuity)(LPDIRECTSOUNDSTREAM);
    void (METHOD *flush)(LPDIRECTSOUNDSTREAM);
};

enum { rate = sound_output_rate, after_ms = 100, room_effect = 9, room_delay = 3 * rate / 20,
       rooms_frames = rate / 10 };

/* Sample I: none zero, at least 3000 from zero, the odd ones below it. */
static int16_t sample(unsigned i)
{
    int value = (int)(3000 + (i * 7919u) % 5000u);
    return (int16_t)(i % 2 ? -value : value);
}

/* Each work call's milliseconds on the test clock, and the move made
   before it (0 for none, else the number of the row of LEVELS below). The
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

/* "voice": the routes' levels (bins 0, 1, 4 and 5) at the start and after
   each move, in hundredths of a decibel. Row 7 sets the voice's own volume
   to -600 (its levels as row 6's), and row 10 gives the fourth route bin 2
   in place of bin 5, at another level. */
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
/* "stream": its level to bin 11 at the start and after each move: to
   nothing and on its way back at once (moves 2 and 3, 5 and 6), and to
   nothing to stay (move 9; move 10 leaves it there) before it comes back. */
static const LONG stream_levels[pace_moves + 1] = {0, -300, -10000, -1500, -800, -10000, -400, -1200, -600,
                                                   -10000, -10000, -2000, 0};
enum { volume_row = 7, relist_row = 10, relisted_bin = 2 };

/* "rooms": the work calls (milliseconds, the move), and bin 10's level
   after each move: the first 20 ms after the sound's start, the next ones
   20, 5 and 15 ms apart, all inside the sound's 0.1 s; then the
   reflection's time. */
static const struct { unsigned short ms, move; } room_pace[] = {
    REST, {20, 1}, {5, 2}, {15, 3}, {20, 4}, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
};
static const LONG room_levels[5] = {0, -600, -1500, -300, -900};
enum { room_steps = sizeof(room_pace) / sizeof(room_pace[0]), room_ms = 280, room_moves = 4 };

static int16_t sound[pace_ms * (rate / 1000) + after_ms * (rate / 1000)];

/* "impulse": each buffer's samples (a second, silence until a start
   writes the curve), the starts, and the work after each (milliseconds). */
enum { impulse_frames = rate, impulse_starts = 3, impulse_work_ms = 60, impulse_rest_ms = 600 };
static int16_t impulse_samples[2][impulse_frames];

/* "restart": the stream's levels on bins 0 and 1 (the first sound's, the
   ones it is moving to when it is cut off, the next sound's), the time
   from a sound's first frame to the move and from the move to the next
   packet, and the packet that ends there by itself. */
static const LONG restart_levels[3][2] = {{0, -600}, {-1200, -300}, {-300, -1500}};
enum { restart_starts = 3, restart_work_ms = 60, restart_glide_ms = 5,
       restart_frames = (restart_work_ms + restart_glide_ms) * (rate / 1000) };

static int room_on(void)
{
    DSEFFECTIMAGELOC location = {room_effect, 10};
    LPDSEFFECTIMAGEDESC image = NULL;
    if (XAudioDownloadEffectsImage("room", &location, XAUDIO_DOWNLOADFX_XBESECTION, &image) != S_OK || !image)
        return 0;
    DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION room;
    memset(&room, 0, sizeof(room));
    room.effectType = DSFX_EFFECT_TYPE_I3DL2REVERB;
    room.I3DL2Reverb.flDecayTime = 1;
    room.I3DL2Reverb.flDecayHFRatio = 1;
    room.I3DL2Reverb.flReflectionsDelay = (float)room_delay / rate;
    room.I3DL2Reverb.lReverb = -10000;
    room.I3DL2Reverb.flHFReference = 5000;
    XAudioSetEffectData(room_effect, &room, NULL);
    return 1;
}

/* A route's levels as the game's level calls give them: every route's
   pair, matched to the voice's routes by bin. */
static void level_pairs(const LONG *row, const DWORD *bins, unsigned count, DSMIXBINVOLUMEPAIR *pairs)
{
    for (unsigned i = 0; i < count; ++i)
        pairs[i] = (DSMIXBINVOLUMEPAIR){bins[i], row[i]};
}

static int play_voice(LPDIRECTSOUND device)
{
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &format, NULL, 0};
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
            IDirectSoundBuffer_SetVolume(b, -600);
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
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR submix_pairs[2] = {{0, 0}, {1, 0}};
    DSMIXBINS submix_list = {2, submix_pairs};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), DSBCAPS_FXIN2, 0, NULL, NULL, 11};
    LPDIRECTSOUNDBUFFER submix = NULL;
    if (IDirectSound_CreateSoundBuffer(device, &desc, &submix, NULL) != S_OK || !submix)
        return 0;
    IDirectSoundBuffer_SetMixBins(submix, &submix_list);
    IDirectSoundBuffer_Play(submix, 0, 0, 0);
    DSSTREAMDESC stream_desc = {0, 2, &format, NULL, NULL, 0};
    LPDIRECTSOUNDSTREAM stream = NULL;
    if (IDirectSound_CreateSoundStream(device, &stream_desc, &stream, NULL) != S_OK || !stream)
        return 0;
    const struct stream_calls *calls = (const void *)stream->methods;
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
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR pairs[5] = {{6, 0}, {8, 0}, {7, 0}, {9, 0}, {10, 0}};
    DSMIXBINS list = {5, pairs};
    DSMIXBINVOLUMEPAIR room_pair = {10, 0};
    DSMIXBINS room_list = {1, &room_pair};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), DSBCAPS_CTRL3D, 0, &format, NULL, 0};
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
static void impulse_work(LPDIRECTSOUND device, unsigned ms)
{
    for (unsigned done = 0; done < ms; done += 20) {
        IDirectSound_CommitDeferredSettings(device);
        test_advance(20);
        DirectSoundDoWork();
    }
}

/* A start of the curve in B as sound_driver_trigger_impulse makes it: with REWRITE the
   pause, the rewrite through the lock and the resume first (a new curve),
   then the seek to the first byte and full volume, GAP_MS between those
   two. Prints START. */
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
    IDirectSoundBuffer_SetVolume(b, 0);
}

static int play_impulse(LPDIRECTSOUND device)
{
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    LPDIRECTSOUNDBUFFER b[2] = {NULL, NULL};
    for (unsigned i = 0; i < 2; ++i) {
        DSMIXBINVOLUMEPAIR pair = {14, 0};
        DSMIXBINS bins = {1, &pair};
        DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &format, &bins, 0};
        DirectSoundCreateBuffer(&desc, &b[i]);
        if (!b[i])
            return 0;
        IDirectSoundBuffer_SetBufferData(b[i], impulse_samples[i], sizeof(impulse_samples[i]));
        IDirectSoundBuffer_SetHeadroom(b[i], 0);
        IDirectSoundBuffer_SetVolume(b[i], -10000);
        IDirectSoundBuffer_Play(b[i], 0, 0, 1); /* the game's flag 1: looping */
    }
    impulse_work(device, 100);
    impulse_start(b[0], 1, 1, 0);
    impulse_work(device, impulse_work_ms);
    IDirectSoundBuffer_Pause(b[0], DSBPAUSE_PAUSE);
    impulse_start(b[1], 2, 1, 1);
    impulse_work(device, impulse_work_ms);
    IDirectSoundBuffer_SetVolume(b[1], -600);
    impulse_work(device, impulse_rest_ms);
    impulse_start(b[1], 3, 0, 0);
    impulse_work(device, impulse_work_ms);
    IDirectSoundBuffer_Release(b[0]);
    IDirectSoundBuffer_Release(b[1]);
    return 1;
}

/* A packet of the sound's first FRAMES frames for the stream, at the
   levels ROW gives; prints START for NUMBER. */
static int restart_packet(LPDIRECTSOUNDSTREAM stream, const LONG *row, unsigned frames, unsigned number)
{
    static DWORD done_bytes[restart_starts + 1], status[restart_starts + 1];
    const struct stream_calls *calls = (const void *)stream->methods;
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
    impulse_work(device, restart_work_ms);
    level_pairs(row, bins, 2, pairs);
    IDirectSoundStream_SetMixBinVolumes(stream, &list);
    IDirectSound_CommitDeferredSettings(device);
    test_advance(restart_glide_ms);
    DirectSoundDoWork();
}

static int play_restart(LPDIRECTSOUND device)
{
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSSTREAMDESC desc = {0, 2, &format, NULL, NULL, 0};
    LPDIRECTSOUNDSTREAM stream = NULL;
    if (IDirectSound_CreateSoundStream(device, &desc, &stream, NULL) != S_OK || !stream)
        return 0;
    const struct stream_calls *calls = (const void *)stream->methods;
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
    impulse_work(device, restart_work_ms);
    calls->release(stream);
    return played;
}

/* A live submix can carry different samples on its left and right sides. */
static int mixed_centre(void)
{
    enum { frames = sound_block_frames };
    struct sound_pair middle[frames] = {0}, rear[frames] = {0};
    struct sound_mix mix = {.centre = middle, .rear = rear};
    struct voice_settings sends = {.routed = 1, .count = 2, .pairs = {{2, 0}, {3, 0}}, .levels = {1, 1}};
    const struct sound_pair samples[] = {{2400, -800}, {-2400, 800}, {1600, -1600}, {0, 3200}};
    sound_device.buffers = calloc(1, sizeof *sound_device.buffers);
    if (!sound_device.buffers)
        return 1;
    sound_device.light_spatial = 1;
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
    /* the sound begins 0.1 s after the device, so the device's frame is not
       the voice's age */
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
