/* The numbers the game gives the device, one at a time, over a known sound:
   for test.py, which measures what comes out (frequency, level and time) and
   compares it with what the number stands for.

     numbers_test WHAT RATE HZ MS [NUMBER ...]

   One voice plays a sine of HZ, sampled RATE times a second, for MS. WHAT
   names the number and NUMBER is its value, as the game hands it over:

     pitch P                      a stream's pitch
     volume V | bus V | send BIN V | headroom H
                                  a stream's volume, its buffer's, one bin's
                                  level, a buffer's headroom
     filter MODE Q W0 W1 [W2 W3]  a stream's filter, its words in hex
     bus_filter MODE Q W0 W1      the same on the buffer a stream feeds
     both DELAY DELTA CUTOFF AMPLITUDE | vibrato DELAY DELTA PITCH
                                  a stream's two oscillators
     envelope ATTACK RELEASE AT   the envelope, and the flush after AT ms
     source DIRECT HF ROOM ROOMHF BLOCKED THROUGH THROUGH_LF
                                  a 3D buffer's room settings (the last in
                                  thousandths); it plays to the front left
     room LEVEL HF DECAY RATIO EARLY EARLY_AT LATE LATE_AT DIFFUSION DENSITY REFERENCE
                                  the first room, heard alone (times and
                                  ratios in thousandths)

   HZ 0 is one click in place of the sine. The device is on the test clock,
   with the output and the channels the environment names, and gets the game's
   work call every 10 ms. The first frame of the recording is the sound's
   first. It prints DONE. It builds for Linux. */
#include "checks.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundCreateBuffer, 8);
ENTRY(DirectSoundDoWork, 0);
ENTRY(IDirectSoundBuffer_SetFilter, 8);
ENTRY(IDirectSoundBuffer_SetHeadroom, 8);
ENTRY(IDirectSoundBuffer_SetI3DL2Source, 12);
ENTRY(IDirectSoundBuffer_SetVolume, 8);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSound_CreateSoundStream, 16);
ENTRY(IDirectSoundStream_FlushEx, 16);
ENTRY(IDirectSoundStream_SetEG, 8);
ENTRY(IDirectSoundStream_SetFilter, 8);
ENTRY(IDirectSoundStream_SetLFO, 8);
ENTRY(IDirectSoundStream_SetMixBins, 8);
ENTRY(IDirectSoundStream_SetOutputBuffer, 8);
ENTRY(IDirectSoundStream_SetPitch, 8);
ENTRY(IDirectSoundStream_SetVolume, 8);
ENTRY(IDirectSound_Release, 4);
ENTRY(XAudioDownloadEffectsImage, 16);
ENTRY(XAudioSetEffectData, 12);

struct stream_calls {
    void *unused0;
    void (METHOD *release)(LPDIRECTSOUNDSTREAM);
    void *unused2;
    HRESULT (METHOD *status)(LPDIRECTSOUNDSTREAM, DWORD *);
    HRESULT (METHOD *submit)(LPDIRECTSOUNDSTREAM, XMEDIAPACKET *, XMEDIAPACKET *);
};

enum { step_ms = 10, loud = 8000, most_numbers = 11, room_effect = 9 };

static long number[most_numbers];

/* HZ of a sound that is sampled RATE times a second; 0: one click. */
static int16_t *make(unsigned rate, double hz, unsigned frames)
{
    int16_t *sound = calloc(frames, sizeof(*sound));
    for (unsigned i = 0; sound && hz > 0 && i < frames; ++i)
        sound[i] = (int16_t)lrint(loud * sin(2 * 3.14159265358979323846 * hz * i / rate));
    if (sound && hz <= 0)
        sound[0] = 2 * loud;
    return sound;
}

static DSFILTERDESC filter_of(const long *n)
{
    DSFILTERDESC d = {(DWORD)n[0], (DWORD)n[1], {(DWORD)n[2], (DWORD)n[3], (DWORD)n[4], (DWORD)n[5]}};
    return d;
}

/* A buffer with no samples of its own: the input a stream feeds. */
static LPDIRECTSOUNDBUFFER input(DWORD flags, DWORD bin, DWORD out)
{
    DSMIXBINVOLUMEPAIR pair = {out, 0};
    DSMIXBINS bins = {1, &pair};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), flags, 0, NULL, &bins, bin};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (b)
        IDirectSoundBuffer_Play(b, 0, 0, 0);
    return b;
}

static int room_on(void)
{
    DSEFFECTIMAGELOC location = {room_effect, 10};
    LPDSEFFECTIMAGEDESC image = NULL;
    if (XAudioDownloadEffectsImage("room", &location, XAUDIO_DOWNLOADFX_XBESECTION, &image) != S_OK || !image)
        return 0;
    DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION room;
    memset(&room, 0, sizeof(room));
    room.effectType = DSFX_EFFECT_TYPE_I3DL2REVERB;
    room.I3DL2Reverb.lRoom = number[0];
    room.I3DL2Reverb.lRoomHF = number[1];
    room.I3DL2Reverb.flDecayTime = (float)number[2] / 1000;
    room.I3DL2Reverb.flDecayHFRatio = (float)number[3] / 1000;
    room.I3DL2Reverb.lReflections = number[4];
    room.I3DL2Reverb.flReflectionsDelay = (float)number[5] / 1000;
    room.I3DL2Reverb.lReverb = number[6];
    room.I3DL2Reverb.flReverbDelay = (float)number[7] / 1000;
    room.I3DL2Reverb.flDiffusion = (float)number[8];
    room.I3DL2Reverb.flDensity = (float)number[9];
    room.I3DL2Reverb.flHFReference = (float)number[10];
    XAudioSetEffectData(room_effect, &room, NULL);
    return 1;
}

/* What the number asks of the voice, before its first frame. */
static int ask(const char *what, LPDIRECTSOUNDSTREAM s)
{
    LPDIRECTSOUNDBUFFER b = NULL;
    if (!strcmp(what, "pitch")) {
        IDirectSoundStream_SetPitch(s, number[0]);
    } else if (!strcmp(what, "volume")) {
        IDirectSoundStream_SetVolume(s, number[0]);
    } else if (!strcmp(what, "send")) {
        DSMIXBINVOLUMEPAIR pair = {(DWORD)number[0], number[1]};
        DSMIXBINS bins = {1, &pair};
        IDirectSoundStream_SetMixBins(s, &bins);
    } else if (!strcmp(what, "filter")) {
        DSFILTERDESC d = filter_of(number);
        IDirectSoundStream_SetFilter(s, &d);
    } else if (!strcmp(what, "both") || !strcmp(what, "vibrato")) {
        DSLFODESC d;
        memset(&d, 0, sizeof(d));
        d.dwLFO = !strcmp(what, "vibrato");
        d.dwDelay = (DWORD)number[0];
        d.dwDelta = (DWORD)number[1];
        if (d.dwLFO) {
            d.lPitchModulation = number[2];
        } else {
            d.lFilterCutOffRange = number[2];
            d.lAmplitudeModulation = number[3];
        }
        IDirectSoundStream_SetLFO(s, &d);
    } else if (!strcmp(what, "envelope")) {
        DSENVELOPEDESC d;
        memset(&d, 0, sizeof(d));
        d.dwEG = DSEG_AMPLITUDE;
        d.dwMode = DSEG_MODE_ATTACK;
        d.dwAttack = (DWORD)number[0];
        d.dwRelease = (DWORD)number[1];
        d.dwSustain = 255;
        IDirectSoundStream_SetEG(s, &d);
    } else if (!strcmp(what, "room")) {
        DSMIXBINVOLUMEPAIR pair = {10, 0};
        DSMIXBINS bins = {1, &pair};
        IDirectSoundStream_SetMixBins(s, &bins);
        /* the front left return alone, so that the front left speaker has one echo */
        return room_on() && input(DSBCAPS_FXIN2, 15, 6) != NULL;
    } else if (!strcmp(what, "source")) {
        if ((b = input(DSBCAPS_MIXIN | DSBCAPS_CTRL3D, 0, 0)) == NULL)
            return 0;
        DSI3DL2BUFFER d;
        memset(&d, 0, sizeof(d));
        d.lDirect = number[0];
        d.lDirectHF = number[1];
        d.lRoom = number[2];
        d.lRoomHF = number[3];
        d.Obstruction.lHFLevel = number[4];
        d.Occlusion.lHFLevel = number[5];
        d.Occlusion.flLFRatio = (float)number[6] / 1000;
        IDirectSoundBuffer_SetI3DL2Source(b, &d, DS3D_IMMEDIATE);
    } else if ((b = input(DSBCAPS_MIXIN, 0, 0)) == NULL) {
        return 0;
    } else if (!strcmp(what, "bus")) {
        IDirectSoundBuffer_SetVolume(b, number[0]);
    } else if (!strcmp(what, "headroom")) {
        IDirectSoundBuffer_SetHeadroom(b, (DWORD)number[0]);
    } else if (!strcmp(what, "bus_filter")) {
        DSFILTERDESC d = filter_of(number);
        IDirectSoundBuffer_SetFilter(b, &d);
    } else {
        return 0;
    }
    if (b)
        IDirectSoundStream_SetOutputBuffer(s, b);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc < 5 || argc > 5 + most_numbers) {
        printf("usage: numbers_test WHAT RATE HZ MS [NUMBER ...]\n");
        return 2;
    }
    unsigned rate = (unsigned)atoi(argv[2]), lasts_ms = (unsigned)atoi(argv[4]);
    for (int i = 5; i < argc; ++i)
        number[i - 5] = strtol(argv[i], NULL, 0);
    /* twice the time and more: a pitch of two octaves up reads that much sooner */
    unsigned frames = (unsigned)((uint64_t)rate * lasts_ms / 1000 * 9) + 1;
    int16_t *sound = make(rate, atof(argv[3]), frames);
    test_clock(1000);
    LPDIRECTSOUND device = NULL;
    WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR left = {0, 0};
    DSMIXBINS bins = {1, &left};
    DSSTREAMDESC desc;
    memset(&desc, 0, sizeof(desc));
    desc.lpwfxFormat = &format;
    desc.dwMaxAttachedPackets = 2;
    LPDIRECTSOUNDSTREAM s = NULL;
    if (!sound || DirectSoundCreate(NULL, &device, NULL) != S_OK ||
        IDirectSound_CreateSoundStream(device, &desc, &s, NULL) != S_OK) {
        printf("FAIL no device or no stream\n");
        return 1;
    }
    /* alone it plays to the front left; into a buffer, the buffer does */
    if (strncmp(argv[1], "bus", 3) && strcmp(argv[1], "headroom") && strcmp(argv[1], "source"))
        IDirectSoundStream_SetMixBins(s, &bins);
    const struct stream_calls *calls = (const void *)s->methods;
    static DWORD done_bytes, status;
    XMEDIAPACKET packet = {sound, frames * sizeof(*sound), &done_bytes, &status, NULL, NULL};
    if (!ask(argv[1], s) || calls->submit(s, &packet, NULL) != S_OK) {
        printf("FAIL the voice\n");
        return 1;
    }
    for (unsigned spent = 0; spent < lasts_ms; spent += step_ms) {
        if (!strcmp(argv[1], "envelope") && (long)spent == number[2])
            IDirectSoundStream_FlushEx(s, 0, DSSTREAMFLUSHEX_ASYNC | DSSTREAMFLUSHEX_ENVELOPE);
        test_advance(step_ms);
        DirectSoundDoWork();
    }
    calls->release(s);
    IDirectSound_Release(device);
    free(sound);
    printf("DONE\n");
    return 0;
}
