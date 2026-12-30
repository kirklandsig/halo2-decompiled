/* Plays six sounds at once, each on a speaker bin of its own, for test_speakers.py.
   The program takes one argument, the word "speakers". It makes the device on
   the real clock with the output and the speakers that the settings name. The
   line SPEAKERS has the device's answer to the game's question for the
   speakers: the call's result and the value. Then it plays six sounds of one
   channel and half a second, each on one speaker's bin at full level: front
   left 0, front right 1, center 2, low frequency 3, rear left 4, rear right 5.
   It ends with DONE. No sample is zero, and test_speakers.py makes the same
   ones, so it can hold each channel of the output against its own sound. */
#include "checks.h"
#include <stdio.h>
#include <string.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundDoWork, 0);
ENTRY(DirectSoundUseLightHRTF4Channel, 0);
ENTRY(IDirectSound_GetSpeakerConfig, 8);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSound_Release, 4);

enum { rate = sound_output_rate, sound_ms = 500, frames = rate * sound_ms / 1000, sounds = 6,
       work_interval_ms = 50, spare_ms = 300, wait_ms = sound_ms + spare_ms };

/* Return sample I of sound C. Every sample is negative for odd C and
   positive for even C. No two sounds share a run of samples. */
static int16_t sample(unsigned c, unsigned i)
{
    int value = (int)(1000 * (c + 1) + (i * (7919u + 104729u * c)) % 3000u);
    return (int16_t)(c % 2 ? -value : value);
}

static int16_t sound[sounds][frames];

/* A buffer that plays sound C from its start on bin C alone, or NULL. */
static LPDIRECTSOUNDBUFFER play(unsigned c)
{
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR pair = {c, 0};
    DSMIXBINS bins = {1, &pair};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &format, &bins, 0};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (b) {
        IDirectSoundBuffer_SetHeadroom(b, 0);
        IDirectSoundBuffer_SetBufferData(b, sound[c], frames * 2);
        IDirectSoundBuffer_Play(b, 0, 0, 0);
    }
    return b;
}

static int speakers(void)
{
    for (unsigned c = 0; c < sounds; ++c)
        for (unsigned i = 0; i < frames; ++i)
            sound[c][i] = sample(c, i);
    LPDIRECTSOUND device = NULL;
    if (DirectSoundCreate(NULL, &device, NULL) != S_OK || !device) {
        printf("FAIL no device\n");
        return 1;
    }
    /* Selecting the ears must leave these six unplaced voices alone. */
    DirectSoundUseLightHRTF4Channel();
    DWORD config = 0xffffffff;
    HRESULT answer = IDirectSound_GetSpeakerConfig(device, &config);
    printf("SPEAKERS %ld %lu\n", (long)answer, (unsigned long)config);
    LPDIRECTSOUNDBUFFER buffers[sounds];
    for (unsigned c = 0; c < sounds; ++c)
        if (!(buffers[c] = play(c))) {
            printf("FAIL no buffer %u\n", c);
            return 1;
        }
    /* Keep making the game's work call for spare_ms past the end of the sounds. */
    for (unsigned spent = 0; spent < wait_ms; spent += work_interval_ms) {
        test_pause_ms(work_interval_ms);
        DirectSoundDoWork();
    }
    for (unsigned c = 0; c < sounds; ++c)
        IDirectSoundBuffer_Release(buffers[c]);
    IDirectSound_Release(device);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2 || strcmp(argv[1], "speakers")) {
        printf("usage: surround_test speakers\n");
        return 2;
    }
    int code = speakers();
    printf("DONE\n");
    fflush(stdout);
    return code;
}
