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
   device's gains. It builds for Linux. */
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
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSound_Release, 4);

enum { rate = sound_output_rate, frames = rate / 10, gap_ms = 100, step_ms = 20 };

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

static int16_t sound[frames];

/* One position: a 3D buffer as the game makes its voices, played once
   from its start, the device given its work call every step_ms of the
   test clock until the sound and the gap after it are rendered. */
static int play_at(const float *at)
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
    for (unsigned spent = 0; spent < 1000 * frames / rate + gap_ms; spent += step_ms) {
        test_advance(step_ms);
        DirectSoundDoWork();
    }
    IDirectSoundBuffer_Release(b);
    return 1;
}

static int run(int light, int turned)
{
    for (unsigned i = 0; i < frames; ++i)
        sound[i] = sample(i);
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
    IDirectSound_SetPosition(device, 0, 0, 0, DS3D_IMMEDIATE);
    if (turned)
        IDirectSound_SetOrientation(device, 1, 0, 0, 0, 1, 0, DS3D_IMMEDIATE);
    else
        IDirectSound_SetOrientation(device, 0, 0, 1, 0, 1, 0, DS3D_IMMEDIATE);
    for (unsigned i = 0; i < sizeof(positions) / sizeof(positions[0]); ++i) {
        printf("POSITION %u %.9g %.9g %.9g\n", i, positions[i][0], positions[i][1], positions[i][2]);
        if (!play_at(positions[i])) {
            printf("FAIL no buffer %u\n", i);
            return 1;
        }
    }
    IDirectSound_Release(device);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 4 || strcmp(argv[1], "positions") || (strcmp(argv[2], "light") && strcmp(argv[2], "plain")) ||
        (strcmp(argv[3], "ahead") && strcmp(argv[3], "turned"))) {
        printf("usage: positions_test positions light|plain ahead|turned\n");
        return 2;
    }
    int code = run(!strcmp(argv[2], "light"), !strcmp(argv[3], "turned"));
    printf("DONE\n");
    fflush(stdout);
    return code;
}
