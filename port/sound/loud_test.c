/* A mix that is louder than the output can hold, for test.py's "full scale"
   (test_numbers.py): 24 looped voices of one 1 kHz sine, each at full level on
   the front left speaker and 6 dB lower on the front right. The first 12,
   which add up to just under full scale, play alone for 0.5 s, then all 24 for
   0.5 s, then the first 12 again for a second. Every sample has to be the sum,
   cut flat where 16 bits do not hold it.

   The device is on the test clock, with the output and the channels that the
   environment names, and gets the game's work call every 10 ms. It prints LOUD
   (the frames of each of the three parts) and DONE. It builds for Linux. */
#include "checks.h"
#include <math.h>
#include <stdio.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundCreateBuffer, 8);
ENTRY(DirectSoundDoWork, 0);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_StopEx, 16);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSound_Release, 4);

enum { rate = sound_output_rate, voices = 24, first = 12, level = 2700, step_ms = 10 };
enum { hz = 1000, frames = rate / hz * 10 }; /* whole cycles */

static int16_t sine[frames];
static LPDIRECTSOUNDBUFFER voice[voices];

static void play(unsigned from, unsigned to)
{
    for (unsigned i = from; i < to; ++i)
        IDirectSoundBuffer_Play(voice[i], 0, 0, play_looping);
}

static unsigned work(unsigned ms)
{
    for (unsigned spent = 0; spent < ms; spent += step_ms) {
        test_advance(step_ms);
        DirectSoundDoWork();
    }
    return ms * (rate / 1000);
}

int main(void)
{
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR pairs[] = {{bin_direct_front_left, 0}, {bin_direct_front_right, -600}};
    DSMIXBINS bins = {2, pairs};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &format, &bins, 0};
    LPDIRECTSOUND device = NULL;
    for (unsigned i = 0; i < frames; ++i)
        sine[i] = (int16_t)lrint(level * sin(2 * 3.14159265358979323846 * hz * i / rate));
    test_clock(1000);
    if (DirectSoundCreate(NULL, &device, NULL) != S_OK || !device) {
        printf("FAIL no device\n");
        return 1;
    }
    for (unsigned i = 0; i < voices; ++i) {
        DirectSoundCreateBuffer(&desc, &voice[i]);
        if (!voice[i]) {
            printf("FAIL no buffer %u\n", i);
            return 1;
        }
        IDirectSoundBuffer_SetHeadroom(voice[i], 0);
        IDirectSoundBuffer_SetBufferData(voice[i], sine, frames * sizeof(*sine));
    }
    play(0, first);
    unsigned under = work(500);
    play(first, voices);
    unsigned over = work(500);
    for (unsigned i = first; i < voices; ++i)
        IDirectSoundBuffer_StopEx(voice[i], 0, 0);
    unsigned after = work(1000);
    printf("LOUD %u %u %u\n", under, over, after);
    for (unsigned i = 0; i < voices; ++i)
        IDirectSoundBuffer_Release(voice[i]);
    IDirectSound_Release(device);
    printf("DONE\n");
    return 0;
}
