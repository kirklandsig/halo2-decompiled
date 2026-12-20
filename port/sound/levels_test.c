/* The gains the game moves on routes that are not a placed voice's four
   positional ones, for test.py: "levels MODE light|plain" makes the device
   on the test clock with the output and the channels the environment
   names, selects the game's light four-channel positional processing for
   "light" (not for "plain"), and plays one known mono sound while the game's
   kind of calls move its levels, at an uneven pace (the table below), with
   the device's commit call made before every work call as the game makes
   it every frame. MODE:
   - "voice": a voice that is not 3D, routed to the speaker bins 0, 1, 4 and
     5, whose bins' levels move (function_2216f0's calls: the levels alone,
     each one a route's), one of them to nothing and back, then the voice's
     own volume, then one route given another bin (the whole list again);
   - "stream": a stream routed to bin 11, the input of a voice's submix
     (a mix-in buffer that routes bins 0 and 1 at full level, as
     sound_driver_voice_new makes its voices), whose level to bin 11 moves
     (function_2215d0's calls), to nothing and back too;
   - "rooms": a 3D voice as the game makes its voices (bins 6, 8, 7, 9 and
     10 at full level, no distance loss) at (0, 0, 2), with the first of the
     device's rooms programmed as one reflection at full level 0.15 s after
     its input and nothing else, playing a sound of 0.1 s while the level
     of its bin 10, the rooms' input, moves: the room gives back what the
     rooms' bin took by itself, after the sound.
   Every sample of the sound is known and none is zero, so each channel of
   each frame can be checked against the device's gains. It prints LEVELS
   (the mode, the work calls, their milliseconds and the moves), SPEAKERS
   (the device's speaker answer), ROOM (the effect and the delay in frames)
   for "rooms", and DONE. It builds for Linux. */
#define _GNU_SOURCE
#include "checks.h"
#include <float.h>
#include <stdio.h>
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
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSoundStream_SetMixBins, 8);
ENTRY(IDirectSoundStream_SetMixBinVolumes, 8);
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
   5, 5, 160 and 80 ms apart, then one after 600 ms at rest (the game's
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

int main(int argc, char **argv)
{
    if (argc != 4 || strcmp(argv[1], "levels") ||
        (strcmp(argv[2], "voice") && strcmp(argv[2], "stream") && strcmp(argv[2], "rooms")) ||
        (strcmp(argv[3], "light") && strcmp(argv[3], "plain"))) {
        printf("usage: levels_test levels voice|stream|rooms light|plain\n");
        return 2;
    }
    const char *mode = argv[2];
    int rooms = !strcmp(mode, "rooms");
    unsigned steps = rooms ? room_steps : pace_steps, ms = 0, moves = 0;
    for (unsigned step = 0; step < steps; ++step) {
        ms += rooms ? room_pace[step].ms : pace[step].ms;
        moves += (rooms ? room_pace[step].move : pace[step].move) != 0;
    }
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
    int played = rooms ? play_rooms(device) : !strcmp(mode, "voice") ? play_voice(device) : play_stream(device);
    if (!played) {
        printf("FAIL no voice\n");
        return 1;
    }
    IDirectSound_Release(device);
    printf("DONE\n");
    fflush(stdout);
    return 0;
}
