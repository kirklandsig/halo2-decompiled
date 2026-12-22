/* The positional processing, for test.py: "positions MODE LISTENER" makes
   the device on the test clock with the output and the channels the
   environment names, selects the game's light four-channel positional
   processing when MODE is "light" (not for "plain"), turns the listener
   to face +Z ("ahead") or +X ("turned"), both with +Y up, and then plays
   one known mono sound of 0.1 s at each of the positions below in turn, a
   3D buffer each, routed as the game routes its 3D voices (bins 6, 8, 7, 9
   and 10 at full level, no distance attenuation), with 0.1 s of silence
   after each. It prints SPEAKERS (the device's speaker answer), each
   position as POSITION I X Y Z, and DONE. Every sample of the sound is
   known and none is zero (test.py computes them the same way), so each
   channel of each position can be checked sample for sample against the
   device's gains. With "room" after LISTENER the first of the device's
   rooms is programmed before the sounds, as one reflection at full level
   0.15 s after its input and nothing else (no late field, no loss of
   highs, no return buffers, so it comes back on the front pair as it
   went in), and each sound has 0.2 s of silence after it: what the rooms'
   bin took from each position is then in the capture by itself, 0.15 s
   after the sound's own start (ROOM names the effect and the delay in
   frames). "lost" is the same after three sounds with an infinity each
   (a place, a maximum distance, and the room's distance loss at no
   distance), which must leave the others as they are. With "moving" one voice plays a sound of 0.4 s while it goes
   through the positions, a new one every second work call (every 40 ms);
   with "turning" it stays at one place while the listener turns to a new
   facing every fourth work call (MOVING names the work calls and the
   frames each renders). The mixer renders each work call's frames in
   blocks of 256 and a rest, so test.py knows which block follows each
   move: from there a placed voice's gains glide from the old to the new,
   for as long as the move before is old. With
   "restarting" the voice starts its sound again from the first frame at a
   new position every fourth work call, with new data given while it
   plays; with "stopping" it is stopped, moved and played on from where it
   was: a sound that starts has its own place from its first frame, with
   no glide from the place the buffer's last sound had. With "pacing" one
   voice goes through the positions at an uneven pace (the table below:
   moves 40, 20, 60, 5, 160 and 80 ms apart, then four after more than
   half a second at rest, the last with a work call of 1 ms after it),
   each move made as the game makes its own,
   deferred and then committed, with the device's commit call made before
   every work call as the game makes it every frame, so the glides'
   lengths by the voice's pace and by the game's, their least and most,
   and a move that comes before the last has arrived are all in one
   capture (PACING names the work calls, their milliseconds and the
   moves). It builds for Linux. */
#define _GNU_SOURCE
#include "checks.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundCreateBuffer, 8);
ENTRY(DirectSoundDoWork, 0);
ENTRY(DirectSoundUseLightHRTF4Channel, 0);
ENTRY(IDirectSound_GetSpeakerConfig, 8);
ENTRY(IDirectSound_SetPosition, 20);
ENTRY(IDirectSound_SetOrientation, 32);
ENTRY(IDirectSound_CommitDeferredSettings, 4);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_SetMixBins, 8);
ENTRY(IDirectSoundBuffer_SetPosition, 20);
ENTRY(IDirectSoundBuffer_SetMinDistance, 12);
ENTRY(IDirectSoundBuffer_SetMaxDistance, 12);
ENTRY(IDirectSoundBuffer_SetRolloffFactor, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_StopEx, 16);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSound_Release, 4);
ENTRY(XAudioDownloadEffectsImage, 16);
ENTRY(XAudioSetEffectData, 12);

enum { rate = sound_output_rate, frames = rate / 10, gap_ms = 100, room_gap_ms = 200, step_ms = 20,
       room_effect = 9, room_delay = 3 * rate / 20, move_steps = 20, move_hold = 2, turn_hold = 4,
       step_frames = rate / 1000 * step_ms, after_steps = 5 };

/* The positions, the listener at the origin: ahead, to each side, behind,
   between, above, below and coincident. */
static const float positions[][3] = {
    {0, 0, 2}, {-3, 0, 0}, {3, 0, 0}, {0, 0, -1}, {-1, 0, 1}, {1.5f, 0, -0.5f},
    {0, 2, 0}, {1, -1, 2}, {-2, 0.5f, -3}, {0, 0, 0},
};

/* Sample I: none zero, at least 3000 from zero, the odd ones below it. */
static int16_t sample(unsigned i)
{
    int value = (int)(3000 + (i * 7919u) % 5000u);
    return (int16_t)(i % 2 ? -value : value);
}

/* "pacing": each work call's milliseconds on the test clock, and whether
   the voice moves to the next position before it. REST is 20 ms at rest. */
#define REST {20, 0}
static const struct { unsigned short ms, move; } pace[] = {
    REST, REST,                                     /* placed: 40 ms at the first position */
    {20, 1}, REST,                                  /* a move 40 ms after the start, 40 ms to the next */
    {20, 1},                                        /* 40 ms after the last, the next one 20 ms on */
    {20, 1}, REST, REST,                            /* 20 ms after the last, then 60 ms at rest */
    {5, 1},                                         /* 60 ms after the last, the next one 5 ms on */
    {5, 1},                                         /* 5 ms after the last: under a block */
    {20, 1}, REST, REST, REST, REST, REST, REST, REST,  /* 5 ms after the last; then 160 ms at rest */
    {20, 1}, REST, REST, REST,                      /* 160 ms after the last, the next one 80 ms on */
    {20, 1}, REST, REST, REST,                      /* 80 ms after the last: arrives; then 600 ms at rest: */
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
    {20, 1}, REST,                                  /* at rest over half a second: the game's pace, 20 ms */
    {5, 0},                                         /* 550 ms at rest, the last frame of the game 5 ms: */
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, {5, 0},
    {20, 1},                                        /* the game's pace, under a block */
    {600, 0},                                       /* one frame of the game of 600 ms */
    {20, 1}, REST, REST, REST, REST,                /* the game's pace, over half a second: 500 ms to arrive */
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
    REST, REST, REST, REST, REST, REST, REST, REST, REST, REST,
    {5, 0},                                         /* 505 ms at rest, the last frame of the game 5 ms: */
    {1, 1}, REST, REST,                             /* a block, though the block after the move is 48 frames */
};
enum { pace_steps = sizeof(pace) / sizeof(pace[0]), pace_ms = 2726, position_count = 10 };

static int16_t sound[frames], long_sound[move_steps * step_frames], pace_sound[pace_ms * (rate / 1000)];

/* The listener's facings for "turning", +Y up: ahead, to each side,
   behind and between. */
static const float facings[][3] = {{0, 0, 1}, {1, 0, 0}, {0, 0, -1}, {-1, 0, 0}, {0.6f, 0, 0.8f}};

/* The first room, as the game programs its first listener environment
   (the effects image, then the effect's description): one reflection of
   the room's input at full level after room_delay frames. */
static void room_set(float rolloff)
{
    DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION room;
    memset(&room, 0, sizeof(room));
    room.effectType = DSFX_EFFECT_TYPE_I3DL2REVERB;
    room.I3DL2Reverb.flDecayTime = 1;
    room.I3DL2Reverb.flDecayHFRatio = 1;
    room.I3DL2Reverb.flReflectionsDelay = (float)room_delay / rate;
    room.I3DL2Reverb.lReverb = -10000;
    room.I3DL2Reverb.flHFReference = 5000;
    room.I3DL2Reverb.flRoomRolloffFactor = rolloff;
    XAudioSetEffectData(room_effect, &room, NULL);
}

static int room_on(void)
{
    DSEFFECTIMAGELOC location = {room_effect, 10};
    LPDSEFFECTIMAGEDESC image = NULL;
    if (XAudioDownloadEffectsImage("room", &location, XAUDIO_DOWNLOADFX_XBESECTION, &image) != S_OK || !image)
        return 0;
    room_set(0);
    return 1;
}

/* One position: a 3D buffer as the game makes its voices, played once
   from its start, the device given its work call every step_ms of the
   test clock until the sound and the GAP after it are rendered. A
   FARTHEST distance other than the game's has the distance count. */
static int play_at(const float *at, unsigned gap, float farthest)
{
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR pairs[5] = {{6, 0}, {8, 0}, {7, 0}, {9, 0}, {10, 0}};
    DSMIXBINS bins = {5, pairs};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), DSBCAPS_CTRL3D, 0, &format, NULL, 0};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (!b)
        return 0;
    IDirectSoundBuffer_SetMixBins(b, &bins);
    IDirectSoundBuffer_SetMaxDistance(b, farthest, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetMinDistance(b, farthest == FLT_MAX ? FLT_MAX : 1, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetRolloffFactor(b, farthest != FLT_MAX, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetPosition(b, at[0], at[1], at[2], DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetBufferData(b, sound, sizeof(sound));
    IDirectSoundBuffer_Play(b, 0, 0, 0);
    for (unsigned spent = 0; spent < 1000 * frames / rate + gap; spent += step_ms) {
        test_advance(step_ms);
        DirectSoundDoWork();
    }
    IDirectSoundBuffer_Release(b);
    return 1;
}

/* One voice through the positions, or one voice at (1, 0, 2) while the
   listener turns: each move is made between two work calls, so the block
   that follows it is the first of the next work call's frames. With
   restarting or stopping the voice begins anew at each move (every
   turn_hold work calls). */
enum moving_kind { not_moving, moving_source, turning_listener, restarting_sound, stopping_sound };

static int play_moving(LPDIRECTSOUND device, enum moving_kind kind)
{
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR pairs[5] = {{6, 0}, {8, 0}, {7, 0}, {9, 0}, {10, 0}};
    DSMIXBINS bins = {5, pairs};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), DSBCAPS_CTRL3D, 0, &format, NULL, 0};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (!b)
        return 0;
    IDirectSoundBuffer_SetMixBins(b, &bins);
    IDirectSoundBuffer_SetMaxDistance(b, FLT_MAX, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetMinDistance(b, FLT_MAX, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetRolloffFactor(b, 0, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetPosition(b, 1, 0, 2, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetBufferData(b, long_sound, sizeof(long_sound));
    for (unsigned step = 0; step < move_steps + after_steps; ++step) {
        if (step < move_steps && kind == turning_listener) {
            const float *f = facings[step / turn_hold];
            IDirectSound_SetOrientation(device, f[0], f[1], f[2], 0, 1, 0, DS3D_IMMEDIATE);
        } else if (step < move_steps && kind != moving_source) {
            if (step % turn_hold == 0) {
                const float *at = positions[step / turn_hold];
                if (kind == stopping_sound)
                    IDirectSoundBuffer_StopEx(b, 0, 0);
                else
                    IDirectSoundBuffer_SetBufferData(b, long_sound, sizeof(long_sound));
                IDirectSoundBuffer_SetPosition(b, at[0], at[1], at[2], DS3D_IMMEDIATE);
                IDirectSoundBuffer_Play(b, 0, 0, 0);
            }
        } else if (step < move_steps) {
            const float *at = positions[step / move_hold];
            IDirectSoundBuffer_SetPosition(b, at[0], at[1], at[2], DS3D_IMMEDIATE);
        }
        if (!step)
            IDirectSoundBuffer_Play(b, 0, 0, 0);
        test_advance(step_ms);
        DirectSoundDoWork();
    }
    IDirectSoundBuffer_Release(b);
    return 1;
}

/* One voice through the positions (round and round) at the table's pace,
   begun 0.1 s after the device (so the device's frame count is not the
   voice's age: the first move is timed from the voice's first block).
   Each move is the game's kind, a deferred position; the device's commit
   comes before every work call, as the game's does every frame. */
static int play_pacing(LPDIRECTSOUND device)
{
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR pairs[5] = {{6, 0}, {8, 0}, {7, 0}, {9, 0}, {10, 0}};
    DSMIXBINS bins = {5, pairs};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), DSBCAPS_CTRL3D, 0, &format, NULL, 0};
    LPDIRECTSOUNDBUFFER b = NULL;
    unsigned at = 0, total = 0, moves = 0;
    for (unsigned step = 0; step < pace_steps; ++step) {
        total += pace[step].ms;
        moves += pace[step].move;
    }
    printf("PACING %d %u %u\n", pace_steps, total, moves);
    if (total != pace_ms || sizeof(positions) / sizeof(positions[0]) != position_count)
        return 0;
    DirectSoundCreateBuffer(&desc, &b);
    if (!b)
        return 0;
    IDirectSoundBuffer_SetMixBins(b, &bins);
    IDirectSoundBuffer_SetMaxDistance(b, FLT_MAX, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetMinDistance(b, FLT_MAX, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetRolloffFactor(b, 0, DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetPosition(b, positions[0][0], positions[0][1], positions[0][2], DS3D_IMMEDIATE);
    IDirectSoundBuffer_SetBufferData(b, pace_sound, sizeof(pace_sound));
    test_advance(gap_ms);
    DirectSoundDoWork();
    for (unsigned step = 0; step < pace_steps + after_steps; ++step) {
        if (step < pace_steps && pace[step].move) {
            const float *to = positions[++at % position_count];
            IDirectSoundBuffer_SetPosition(b, to[0], to[1], to[2], DS3D_DEFERRED);
        }
        IDirectSound_CommitDeferredSettings(device);
        if (!step)
            IDirectSoundBuffer_Play(b, 0, 0, 0);
        test_advance(step < pace_steps ? pace[step].ms : step_ms);
        DirectSoundDoWork();
    }
    IDirectSoundBuffer_Release(b);
    return 1;
}

static int run(int light, int turned, int room, int lost, enum moving_kind moving, int pacing)
{
    for (unsigned i = 0; i < frames; ++i)
        sound[i] = sample(i);
    for (unsigned i = 0; i < move_steps * step_frames; ++i)
        long_sound[i] = sample(i);
    for (unsigned i = 0; i < sizeof(pace_sound) / sizeof(pace_sound[0]); ++i)
        pace_sound[i] = sample(i);
    test_clock(0);
    LPDIRECTSOUND device = NULL;
    if (DirectSoundCreate(NULL, &device, NULL) != S_OK || !device) {
        printf("FAIL no device\n");
        return 1;
    }
    /* as the game's start-up does, after the device is made */
    if (light)
        DirectSoundUseLightHRTF4Channel();
    DWORD config = 0xffffffff;
    HRESULT answer = IDirectSound_GetSpeakerConfig(device, &config);
    printf("SPEAKERS %ld %lu\n", (long)answer, (unsigned long)config);
    if (room) {
        if (!room_on()) {
            printf("FAIL no room\n");
            return 1;
        }
        printf("ROOM %d %d\n", room_effect, room_delay);
    }
    IDirectSound_SetPosition(device, 0, 0, 0, DS3D_IMMEDIATE);
    if (turned)
        IDirectSound_SetOrientation(device, 1, 0, 0, 0, 1, 0, DS3D_IMMEDIATE);
    else
        IDirectSound_SetOrientation(device, 0, 0, 1, 0, 1, 0, DS3D_IMMEDIATE);
    if (moving) {
        printf("MOVING %d %d\n", move_steps, step_frames);
        if (!play_moving(device, moving)) {
            printf("FAIL no buffer\n");
            return 1;
        }
    }
    if (pacing && !play_pacing(device)) {
        printf("FAIL no buffer\n");
        return 1;
    }
    static const float nowhere[] = {HUGE_VALF, 0, 0}, near[] = {0, 0, 2}, here[] = {0, 0, 0};
    if (lost) {
        int played = play_at(nowhere, room_gap_ms, FLT_MAX) + play_at(near, room_gap_ms, HUGE_VALF);
        room_set(HUGE_VALF);
        played += play_at(here, room_gap_ms, FLT_MAX);
        room_set(0);
        if (played != 3) {
            printf("FAIL no buffer\n");
            return 1;
        }
    }
    for (unsigned i = 0; !moving && !pacing && i < sizeof(positions) / sizeof(positions[0]); ++i) {
        printf("POSITION %u %.9g %.9g %.9g\n", i, positions[i][0], positions[i][1], positions[i][2]);
        if (!play_at(positions[i], room ? room_gap_ms : gap_ms, FLT_MAX)) {
            printf("FAIL no buffer %u\n", i);
            return 1;
        }
    }
    IDirectSound_Release(device);
    return 0;
}

int main(int argc, char **argv)
{
    if ((argc != 4 && argc != 5) || strcmp(argv[1], "positions") ||
        (strcmp(argv[2], "light") && strcmp(argv[2], "plain")) ||
        (strcmp(argv[3], "ahead") && strcmp(argv[3], "turned")) ||
        (argc == 5 && strcmp(argv[4], "room") && strcmp(argv[4], "lost") && strcmp(argv[4], "moving") && strcmp(argv[4], "turning") &&
         strcmp(argv[4], "restarting") && strcmp(argv[4], "stopping") && strcmp(argv[4], "pacing"))) {
        printf("usage: positions_test positions light|plain ahead|turned "
               "[room|lost|moving|turning|restarting|stopping|pacing]\n");
        return 2;
    }
    const char *more = argc == 5 ? argv[4] : "";
    enum moving_kind moving = !strcmp(more, "moving") ? moving_source : !strcmp(more, "turning") ? turning_listener :
                              !strcmp(more, "restarting") ? restarting_sound :
                              !strcmp(more, "stopping") ? stopping_sound : not_moving;
    int code = run(!strcmp(argv[2], "light"), !strcmp(argv[3], "turned"),
                   !strcmp(more, "room") || !strcmp(more, "lost"), !strcmp(more, "lost"), moving,
                   !strcmp(more, "pacing"));
    printf("DONE\n");
    fflush(stdout);
    return code;
}
