/* The device with six speakers, for test.py: "speakers" makes the device
   on the real clock with the output and the channels the environment
   names (HALO2_PORT_SOUND_CHANNELS=6 for six), prints the device's
   speaker answer (SPEAKERS, the word sound_driver_query_surround reads),
   plays six known mono sounds of 0.5 s at once, each routed to one
   speaker bin at full level (front left 0, front right 1, centre 2, low
   frequency 3, rear left 4, rear right 5), gives the device the game's
   work call every 50 ms for 0.8 s, releases it and prints DONE. Every
   sample of each sound is known (test.py computes them the same way) and
   none is zero, so each of the output's channels can be checked sample
   for sample against its bin's sound, and the stereo pair against the
   fold of all six. It builds for Linux and, with the port's Windows
   command, for Windows. */
#define _GNU_SOURCE
#include "checks.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundCreateBuffer, 8);
ENTRY(DirectSoundDoWork, 0);
ENTRY(IDirectSound_GetSpeakerConfig, 8);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSound_Release, 4);

enum { rate = sound_output_rate, frames = rate / 2, sounds = 6 };

/* Sound C's sample I: none zero, the odd ones below zero, far enough
   apart that no two sounds share a run of samples. */
static int16_t sample(unsigned c, unsigned i)
{
    int value = (int)(1000 * (c + 1) + (i * (7919u + 104729u * c)) % 3000u);
    return (int16_t)(c % 2 ? -value : value);
}

static int16_t sound[sounds][frames];

static void pause_ms(unsigned ms)
{
    struct timespec wait = {ms / 1000, (long)(ms % 1000) * 1000000};
    while (nanosleep(&wait, &wait))
        ;
}

/* A buffer playing sound C from its start on bin C alone, or NULL. */
static LPDIRECTSOUNDBUFFER play(unsigned c)
{
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR pair = {c, 0};
    DSMIXBINS bins = {1, &pair};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &format, &bins, 0};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (b) {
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
    DWORD config = 0xffffffff;
    HRESULT answer = IDirectSound_GetSpeakerConfig(device, &config);
    printf("SPEAKERS %ld %lu\n", (long)answer, (unsigned long)config);
    LPDIRECTSOUNDBUFFER buffers[sounds];
    for (unsigned c = 0; c < sounds; ++c)
        if (!(buffers[c] = play(c))) {
            printf("FAIL no buffer %u\n", c);
            return 1;
        }
    for (unsigned spent = 0; spent < 800; spent += 50) {
        pause_ms(50);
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
