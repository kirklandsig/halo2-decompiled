/* How loud the rooms' echo comes back (reverb.c), for test.py. The room's
   four returns are made as the driver makes them (bins 15 to 18 to the
   positional bins 6 to 9), the first room is programmed at full level, and
   one voice plays into the rooms' bin 10 and, for the recording, the centre
   speaker's bin 2:

     echo_test KIND DECAY_MS

   KIND is "noise", "rumble" (noise with little left over 35 Hz), "late" or
   "early" (one click, which the room gives back as its late field alone or as
   its early reflections alone). The sound lasts six seconds, the click one.
   The device is on the test clock with the output and the channels the
   environment names and gets the game's work call every 10 ms. It prints
   ECHO (the sound's frames, the delays of the first reflection and of the
   late field in frames) and DONE. It builds for Linux. */
#include "checks.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundCreateBuffer, 8);
ENTRY(DirectSoundDoWork, 0);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSound_Release, 4);
ENTRY(XAudioDownloadEffectsImage, 16);
ENTRY(XAudioSetEffectData, 12);

enum { rate = sound_output_rate, step_ms = 10, most_ms = 6000, click_ms = 1000, returns = 4,
       room_effect = 9, early_frames = 336, late_frames = 528, level = 4096, rumble_hz = 35 };

static int16_t sound[most_ms * (rate / 1000)];

static void make(const char *kind, unsigned frames)
{
    double part = 1 - exp(-2 * 3.14159265358979323846 * rumble_hz / rate), kept[4] = {0};
    uint32_t noise = 12345;
    for (unsigned i = 0; i < frames; ++i) {
        noise = noise * 1103515245u + 12345u;
        double v = (double)(noise >> 16 & (2 * level - 1)) - level; /* its mean is nothing: a room keeps that longest */
        if (!strcmp(kind, "rumble")) {
            for (unsigned k = 0; k < 4; ++k)
                v = kept[k] += part * (v - kept[k]);
            v *= 16; /* the filter leaves little of the noise */
        }
        sound[i] = (int16_t)lrint(v);
    }
}

static int room_on(int early, int late, unsigned decay_ms)
{
    DSEFFECTIMAGELOC location = {room_effect, 10};
    LPDSEFFECTIMAGEDESC image = NULL;
    if (XAudioDownloadEffectsImage("room", &location, XAUDIO_DOWNLOADFX_XBESECTION, &image) != S_OK || !image)
        return 0;
    DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION room;
    memset(&room, 0, sizeof(room));
    room.effectType = DSFX_EFFECT_TYPE_I3DL2REVERB;
    room.I3DL2Reverb.flDecayTime = (float)decay_ms / 1000;
    room.I3DL2Reverb.flDecayHFRatio = 1;
    room.I3DL2Reverb.lReflections = early ? 0 : -10000;
    room.I3DL2Reverb.flReflectionsDelay = (float)early_frames / rate;
    room.I3DL2Reverb.lReverb = late ? 0 : -10000;
    room.I3DL2Reverb.flReverbDelay = (float)(late_frames - early_frames) / rate;
    room.I3DL2Reverb.flDiffusion = 100;
    room.I3DL2Reverb.flDensity = 100;
    room.I3DL2Reverb.flHFReference = 5000;
    XAudioSetEffectData(room_effect, &room, NULL);
    return 1;
}

static LPDIRECTSOUNDBUFFER room_return(unsigned number)
{
    DSMIXBINVOLUMEPAIR pair = {6 + number, 0};
    DSMIXBINS bins = {1, &pair};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), DSBCAPS_FXIN2, 0, NULL, &bins, 15 + number};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (b)
        IDirectSoundBuffer_Play(b, 0, 0, 0);
    return b;
}

int main(int argc, char **argv)
{
    if (argc != 3 || atoi(argv[2]) <= 0) {
        printf("usage: echo_test noise|rumble|late|early DECAY_MS\n");
        return 2;
    }
    const char *kind = argv[1];
    int click = !strcmp(kind, "late") || !strcmp(kind, "early");
    unsigned lasts_ms = click ? click_ms : most_ms, frames = lasts_ms * (rate / 1000);
    if (click)
        sound[0] = 3 * level;
    else
        make(kind, frames);
    test_clock(1000);
    LPDIRECTSOUND device = NULL;
    if (DirectSoundCreate(NULL, &device, NULL) != S_OK || !device ||
        !room_on(!strcmp(kind, "early"), strcmp(kind, "early") != 0, (unsigned)atoi(argv[2]))) {
        printf("FAIL no device or no room\n");
        return 1;
    }
    LPDIRECTSOUNDBUFFER made[returns + 1] = {NULL};
    for (unsigned i = 0; i < returns; ++i)
        made[i] = room_return(i);
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR pairs[2] = {{10, 0}, {2, 0}};
    DSMIXBINS bins = {sound_output_channels() == 6 ? 2 : 1, pairs};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &format, &bins, 0};
    DirectSoundCreateBuffer(&desc, &made[returns]);
    for (unsigned i = 0; i <= returns; ++i)
        if (!made[i]) {
            printf("FAIL no buffer %u\n", i);
            return 1;
        }
    IDirectSoundBuffer_SetBufferData(made[returns], sound, frames * sizeof(sound[0]));
    IDirectSoundBuffer_Play(made[returns], 0, 0, 0);
    for (unsigned spent = 0; spent < lasts_ms; spent += step_ms) {
        test_advance(step_ms);
        DirectSoundDoWork();
    }
    for (unsigned i = 0; i <= returns; ++i)
        IDirectSoundBuffer_Release(made[i]);
    IDirectSound_Release(device);
    printf("ECHO %u %d %d\nDONE\n", frames, early_frames, late_frames);
    return 0;
}
