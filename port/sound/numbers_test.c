/* Plays a known sound with one kind of the game's numbers set on the device,
   such as a pitch, a volume or a filter. It is for test.py's "the game's
   numbers" (test_numbers.py), which measures the frequency, the level or the
   time that comes out and compares it with what the number stands for. Start
   at main. apply_voice_settings turns WHAT and its numbers into device calls.

     numbers_test WHAT RATE HZ MS [NUMBER ...]

   One voice plays a sine of HZ, sampled RATE times a second. The test
   rounds MS up to a whole 10 ms step. WHAT names the number and NUMBER
   is its value, as the game hands it over:

     pitch P                      a stream's pitch
     volume V | bus V | send BIN V | headroom H
                                  a stream's volume, its buffer's, one bin's
                                  level, a buffer's headroom
     filter MODE Q W0 W1 [W2 W3]  a stream's filter, its words in decimal or 0x hex
     bus_filter MODE Q W0 W1      the same on the buffer a stream feeds
     both DELAY DELTA CUTOFF AMPLITUDE
                                  the oscillator that changes a stream's
                                  filter cutoff and amplitude. This test
                                  leaves the filter off, so only the
                                  amplitude changes the sound.
     vibrato DELAY DELTA PITCH    the oscillator that changes its pitch
     envelope ATTACK RELEASE AT   the envelope, and the flush after AT ms,
                                  a multiple of 10
     source DIRECT HF ROOM ROOMHF BLOCKED THROUGH THROUGH_LF
                                  a 3D buffer's room settings (the last in
                                  thousandths); it plays to the front left
     room LEVEL HF DECAY RATIO EARLY EARLY_AT LATE LATE_AT DIFFUSION DENSITY REFERENCE
                                  the first room, heard alone (times and
                                  ratios in thousandths, DIFFUSION and DENSITY
                                  in hundredths)

     radio [LEVEL HZ GAIN QUALITY HZ GAIN QUALITY]
                                  the radio's bin with its distortion, or with
                                  none set (LEVEL and QUALITY in thousandths,
                                  GAIN in decibels)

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
ENTRY(DirectSoundDoWork, 0);
ENTRY(IDirectSoundBuffer_SetFilter, 8);
ENTRY(IDirectSoundBuffer_SetHeadroom, 8);
ENTRY(IDirectSoundBuffer_SetI3DL2Source, 12);
ENTRY(IDirectSoundBuffer_SetVolume, 8);
ENTRY(IDirectSoundBuffer_Play, 16);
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

enum { step_ms = 10, loud = 8000, most_arguments = 11, bin_first_return = 15 /* of the first room (bus.c) */ };

/* Numeric arguments that follow WHAT RATE HZ MS on the command line. */
static long arguments[most_arguments];
static int arguments_given; /* of ARGUMENTS */

/* A sine of HZ, sampled RATE times a second, or for 0 one click. */
static int16_t *make_test_sound(unsigned rate, double hz, unsigned frames)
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

/* Makes and starts a buffer with no samples of its own, which plays what it is fed to the bin OUT at full level. With the
   flag DSBCAPS_FXIN2 it is fed by all that goes to BIN. With DSBCAPS_MIXIN it is fed by the streams connected to it, and
   BIN says nothing. Returns NULL if the buffer cannot be made. */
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
    if (!test_load_effects(first_room_effect))
        return 0;
    test_set_room(first_room_effect, &(const port_dsi3dl2reverb){
        .lRoom = arguments[0], .lRoomHF = arguments[1],
        .flDecayTime = (float)arguments[2] / 1000, .flDecayHFRatio = (float)arguments[3] / 1000,
        .lReflections = arguments[4], .flReflectionsDelay = (float)arguments[5] / 1000,
        .lReverb = arguments[6], .flReverbDelay = (float)arguments[7] / 1000,
        .flDiffusion = (float)arguments[8], .flDensity = (float)arguments[9], .flHFReference = (float)arguments[10]});
    return 1;
}

/* Loads the effects, and returns 1 if the image with them loads. Then it
   describes the radio's distortion as sound_effect_build_component_block
   does: its kind, then the seven numbers of the command line. Without
   numbers the effect stays as the game finds it. */
static int radio_on(void)
{
    enum { radio_effect = 1, distortion_kind = 4 };
    struct equalizer { float hz, boost_db, quality; };
    union {
        DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION whole;
        struct { DWORD kind; float level; struct equalizer equalizer[2]; } part;
    } description;
    if (!test_load_effects(first_room_effect))
        return 0;
    if (!arguments_given)
        return 1;
    memset(&description, 0, sizeof(description));
    description.part.kind = distortion_kind;
    /* the level and the two qualities are given in thousandths */
    description.part.level = (float)arguments[0] / 1000;
    for (int i = 0; i < 2; ++i) {
        const long *given = arguments + 1 + 3 * i;
        description.part.equalizer[i] = (struct equalizer){(float)given[0], (float)given[1], (float)given[2] / 1000};
    }
    XAudioSetEffectData(radio_effect, &description.whole, NULL);
    return 1;
}

/* Sends the voice to one bin alone, at LEVEL hundredths of a decibel. */
static void send_to_bin(LPDIRECTSOUNDSTREAM s, DWORD bin, long level)
{
    DSMIXBINVOLUMEPAIR pair = {bin, level};
    DSMIXBINS bins = {1, &pair};
    IDirectSoundStream_SetMixBins(s, &bins);
}

/* Applies the requested settings before the voice's first frame.
   Returns 1 if WHAT names a known test and any required input buffer
   and room are ready. The test measures the effect of the settings
   without checking each setter's return value. */
static int apply_voice_settings(const char *what, LPDIRECTSOUNDSTREAM s)
{
    LPDIRECTSOUNDBUFFER b = NULL;
    const int cutoff_and_amplitude = !strcmp(what, "both");
    if (!strcmp(what, "pitch")) {
        IDirectSoundStream_SetPitch(s, arguments[0]);
    } else if (!strcmp(what, "volume")) {
        IDirectSoundStream_SetVolume(s, arguments[0]);
    } else if (!strcmp(what, "send")) {
        send_to_bin(s, (DWORD)arguments[0], arguments[1]);
        return 1;
    } else if (!strcmp(what, "filter")) {
        DSFILTERDESC d = filter_of(arguments);
        IDirectSoundStream_SetFilter(s, &d);
    } else if (cutoff_and_amplitude || !strcmp(what, "vibrato")) {
        DSLFODESC d;
        memset(&d, 0, sizeof(d));
        d.dwLFO = !cutoff_and_amplitude;
        d.dwDelay = (DWORD)arguments[0];
        d.dwDelta = (DWORD)arguments[1];
        if (d.dwLFO) {
            d.lPitchModulation = arguments[2];
        } else {
            d.lFilterCutOffRange = arguments[2];
            d.lAmplitudeModulation = arguments[3];
        }
        IDirectSoundStream_SetLFO(s, &d);
    } else if (!strcmp(what, "envelope")) {
        DSENVELOPEDESC d;
        memset(&d, 0, sizeof(d));
        d.dwEG = DSEG_AMPLITUDE;
        d.dwMode = DSEG_MODE_ATTACK;
        d.dwAttack = (DWORD)arguments[0];
        d.dwRelease = (DWORD)arguments[1];
        d.dwSustain = 255;
        IDirectSoundStream_SetEG(s, &d);
    } else if (!strcmp(what, "room")) {
        send_to_bin(s, bin_rooms, 0);
        /* the front left return alone, so that the front left speaker has one echo */
        return room_on() && input(DSBCAPS_FXIN2, bin_first_return, bin_front_left) != NULL;
    } else if (!strcmp(what, "radio")) {
        send_to_bin(s, bin_radio, 0);
        return radio_on() && input(DSBCAPS_FXIN2, bin_radio, bin_direct_front_left) != NULL;
    } else if (!strcmp(what, "source")) {
        if ((b = input(DSBCAPS_MIXIN | DSBCAPS_CTRL3D, 0, bin_direct_front_left)) == NULL)
            return 0;
        DSI3DL2BUFFER d;
        memset(&d, 0, sizeof(d));
        d.lDirect = arguments[0];
        d.lDirectHF = arguments[1];
        d.lRoom = arguments[2];
        d.lRoomHF = arguments[3];
        d.Obstruction.lHFLevel = arguments[4];
        d.Occlusion.lHFLevel = arguments[5];
        d.Occlusion.flLFRatio = (float)arguments[6] / 1000;
        IDirectSoundBuffer_SetI3DL2Source(b, &d, DS3D_IMMEDIATE);
    } else {
        b = input(DSBCAPS_MIXIN, 0, bin_direct_front_left);
        if (!b)
            return 0;
        if (!strcmp(what, "bus")) {
            IDirectSoundBuffer_SetVolume(b, arguments[0]);
        } else if (!strcmp(what, "headroom")) {
            IDirectSoundBuffer_SetHeadroom(b, (DWORD)arguments[0]);
        } else if (!strcmp(what, "bus_filter")) {
            DSFILTERDESC d = filter_of(arguments);
            IDirectSoundBuffer_SetFilter(b, &d);
        } else {
            return 0;
        }
    }
    /* The input buffer already routes to the front left. A stream without
       a buffer needs that route itself unless it set an explicit send above. */
    if (b) {
        IDirectSoundStream_SetOutputBuffer(s, b);
    } else {
        send_to_bin(s, bin_direct_front_left, 0);
    }
    return 1;
}

int main(int argc, char **argv)
{
    if (argc < 5 || argc > 5 + most_arguments) {
        printf("usage: numbers_test WHAT RATE HZ MS [NUMBER ...]\n");
        return 2;
    }
    unsigned rate = (unsigned)atoi(argv[2]), lasts_ms = (unsigned)atoi(argv[4]);
    arguments_given = argc - 5;
    for (int i = 5; i < argc; ++i)
        arguments[i - 5] = strtol(argv[i], NULL, 0);
    /* nine times as long: at the highest pitch a voice reads four times the output's 48,000 frames a second, and the
       lowest rate a sound has is 22,050 */
    unsigned frames = (unsigned)((uint64_t)rate * lasts_ms / 1000 * 9) + 1;
    int16_t *sound = make_test_sound(rate, atof(argv[3]), frames);
    test_clock(1000);
    LPDIRECTSOUND device = NULL;
    WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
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
    const struct stream_calls *calls = test_stream_calls(s);
    static DWORD done_bytes, status;
    XMEDIAPACKET packet = {sound, frames * sizeof(*sound), &done_bytes, &status, NULL, NULL};
    if (!apply_voice_settings(argv[1], s) || calls->submit(s, &packet, NULL) != S_OK) {
        printf("FAIL the voice\n");
        return 1;
    }
    for (unsigned spent = 0; spent < lasts_ms; spent += step_ms) {
        if (!strcmp(argv[1], "envelope") && (long)spent == arguments[2])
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
