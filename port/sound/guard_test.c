/* The output's guard against full scale, for test.py: "guard" makes the
   device on the test clock with the output and the channels the
   environment names and plays 24 looped voices of one 1 kHz sine, each on
   the front left speaker at full level and on the front right 6 dB under
   it. The first 12 play alone for 0.5 s and add up to just under full
   scale, then all 24 for 0.5 s, twice that, then the first 12 alone again
   for a second. "guard_test deep" plays the same with a 60 Hz sine, whose
   side rises for longer than the guard's line down. It gives the device
   the game's work call every 10 ms, prints GUARD (the frames of each of
   the three parts) and DONE. test.py
   works out the same sums, so it can check that sound under full scale
   comes out as it went in and measure what is left of the sine where the
   voices add up to more than the output can hold. It builds for Linux. */
#include "checks.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundCreateBuffer, 8);
ENTRY(DirectSoundDoWork, 0);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_StopEx, 16);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSound_Release, 4);

enum { rate = sound_output_rate, voices = 24, first = 12, level = 2700, step_ms = 10 };
enum { high = 1000, deep = 60, most_frames = rate / deep };

static int16_t sine[most_frames];
static LPDIRECTSOUNDBUFFER voice[voices];

static void play(unsigned from, unsigned to)
{
    for (unsigned i = from; i < to; ++i)
        IDirectSoundBuffer_Play(voice[i], 0, 0, 1); /* looped */
}

static unsigned work(unsigned ms)
{
    for (unsigned spent = 0; spent < ms; spent += step_ms) {
        test_advance(step_ms);
        DirectSoundDoWork();
    }
    return ms * (rate / 1000);
}

int main(int count, char **words)
{
    unsigned hz = count > 1 && !strcmp(words[1], "deep") ? deep : high;
    unsigned frames = rate / hz * (hz == high ? 10 : 1); /* whole cycles */
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR pairs[] = {{0, 0}, {1, -600}};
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
        IDirectSoundBuffer_SetBufferData(voice[i], sine, frames * sizeof(*sine));
    }
    play(0, first);
    unsigned under = work(500);
    play(first, voices);
    unsigned over = work(500);
    for (unsigned i = first; i < voices; ++i)
        IDirectSoundBuffer_StopEx(voice[i], 0, 0);
    unsigned after = work(1000);
    printf("GUARD %u %u %u\n", under, over, after);
    for (unsigned i = 0; i < voices; ++i)
        IDirectSoundBuffer_Release(voice[i]);
    IDirectSound_Release(device);
    printf("DONE\n");
    return 0;
}
