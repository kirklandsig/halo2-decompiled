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
   frames). With "moving" one voice plays a sound of 0.4 s while it goes
   through the positions, a new one every second work call (every 40 ms);
   with "turning" it stays at one place while the listener turns to a new
   facing every fourth work call (MOVING names the work calls and the
   frames each renders). The mixer renders each work call's frames in
   blocks of 256 and a rest, so test.py knows which block follows each
   move: there a placed voice's gains glide from the old to the new. With
   "restarting" the voice starts its sound again from the first frame at a
   new position every fourth work call, with new data given while it
   plays; with "stopping" it is stopped, moved and played on from where it
   was: a sound that starts has its own place from its first frame, with
   no glide from the place the buffer's last sound had. It builds for
   Linux. */
#define _GNU_SOURCE
#include "checks.h"
#include <float.h>
#include <stdio.h>
#include <string.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundCreateBuffer, 8);
ENTRY(DirectSoundDoWork, 0);
ENTRY(DirectSoundUseLightHRTF4Channel, 0);
ENTRY(IDirectSound_GetSpeakerConfig, 8);
ENTRY(IDirectSound_SetPosition, 20);
ENTRY(IDirectSound_SetOrientation, 32);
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

static int16_t sound[frames], long_sound[move_steps * step_frames];

/* The listener's facings for "turning", +Y up: ahead, to each side,
   behind and between. */
static const float facings[][3] = {{0, 0, 1}, {1, 0, 0}, {0, 0, -1}, {-1, 0, 0}, {0.6f, 0, 0.8f}};

/* The first room, as the game programs its first listener environment
   (the effects image, then the effect's description): one reflection of
   the room's input at full level after room_delay frames. */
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

/* One position: a 3D buffer as the game makes its voices, played once
   from its start, the device given its work call every step_ms of the
   test clock until the sound and the GAP after it are rendered. */
static int play_at(const float *at, unsigned gap)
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

static int run(int light, int turned, int room, enum moving_kind moving)
{
    for (unsigned i = 0; i < frames; ++i)
        sound[i] = sample(i);
    for (unsigned i = 0; i < move_steps * step_frames; ++i)
        long_sound[i] = sample(i);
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
    for (unsigned i = 0; !moving && i < sizeof(positions) / sizeof(positions[0]); ++i) {
        printf("POSITION %u %.9g %.9g %.9g\n", i, positions[i][0], positions[i][1], positions[i][2]);
        if (!play_at(positions[i], room ? room_gap_ms : gap_ms)) {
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
        (argc == 5 && strcmp(argv[4], "room") && strcmp(argv[4], "moving") && strcmp(argv[4], "turning") &&
         strcmp(argv[4], "restarting") && strcmp(argv[4], "stopping"))) {
        printf("usage: positions_test positions light|plain ahead|turned [room|moving|turning|restarting|stopping]\n");
        return 2;
    }
    const char *more = argc == 5 ? argv[4] : "";
    enum moving_kind moving = !strcmp(more, "moving") ? moving_source : !strcmp(more, "turning") ? turning_listener :
                              !strcmp(more, "restarting") ? restarting_sound :
                              !strcmp(more, "stopping") ? stopping_sound : not_moving;
    int code = run(!strcmp(argv[2], "light"), !strcmp(argv[3], "turned"), !strcmp(more, "room"), moving);
    printf("DONE\n");
    fflush(stdout);
    return code;
}
