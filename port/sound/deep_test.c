/* What the device takes out of the mix under 10 Hz (deep.c), for test.py:
   "deep_test" makes the device on the test clock with the output and the
   channels the environment names and plays three parts.

   The tones: 5, 10, 20, 40 and 1,000 Hz, each on a speaker of its own and
   one speaker with nothing, all at once with six speakers and two at a time
   with the pair, each lot for 1.6 s.

   The swing: on the front left speaker two voices of 4 Hz of 20,000 steps
   each, so over full scale together, and a 1 kHz tone of 3,000 that is
   heard; the front right has a third of that tone. They last 2 s.

   The cut: one voice of 4 Hz of 20,000 on the front left that begins and
   ends at its top, as a sound that is cut off does, for 1 s.

   Half a second of nothing lies before each part and two seconds after the
   last. It gives the device the game's work call every 10 ms and prints
   DEEP (the frames of a lot of tones, of the swing, of the cut and of the
   two silences) and DONE. test.py works out the same sounds and the filter on its own. It
   builds for Linux. */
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

enum { rate = sound_output_rate, step_ms = 10, before_ms = 500, tone_ms = 1600, swing_ms = 2000, cut_ms = 1000, after_ms = 2000 };
enum { tone_level = 8000, swing_hz = 4, swing_level = 20000, heard_hz = 1000, heard_level = 3000, longest = rate / swing_hz };

static const unsigned tones[] = {5, 10, 20, 40, 1000, 0};
enum { tone_count = sizeof(tones) / sizeof(tones[0]) };
static LPDIRECTSOUND device;

struct voice { LPDIRECTSOUNDBUFFER buffer; int16_t wave[longest]; };
static struct voice voices[tone_count + 4];
static unsigned made;

/* one voice of whole cycles of HZ, looped, on the speaker of the bin; a
   cosine begins at its top */
static int play(unsigned bin, unsigned hz, unsigned level, int cosine)
{
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, 2 * rate, 2, 16, 0};
    DSMIXBINVOLUMEPAIR pair = {bin, 0};
    DSMIXBINS bins = {1, &pair};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &format, &bins, 0};
    struct voice *v = &voices[made++];
    unsigned frames = rate / hz;
    for (unsigned i = 0; i < frames; ++i) {
        double turn = 2 * 3.14159265358979323846 * i / frames;
        v->wave[i] = (int16_t)lrint(level * (cosine ? cos(turn) : sin(turn)));
    }
    DirectSoundCreateBuffer(&desc, &v->buffer);
    if (!v->buffer)
        return 0;
    IDirectSoundBuffer_SetBufferData(v->buffer, v->wave, frames * sizeof(v->wave[0]));
    IDirectSoundBuffer_Play(v->buffer, 0, 0, 1); /* looped */
    return 1;
}

static void end_all(void)
{
    while (made) {
        LPDIRECTSOUNDBUFFER b = voices[--made].buffer;
        IDirectSoundBuffer_StopEx(b, 0, 0);
        IDirectSoundBuffer_Release(b);
    }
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
    test_clock(1000);
    if (DirectSoundCreate(NULL, &device, NULL) != S_OK || !device) {
        printf("FAIL no device\n");
        return 1;
    }
    unsigned speakers = sound_output_channels(), ok = 1;
    unsigned before = work(before_ms), lot = 0, swing, cut, after;
    for (unsigned first = 0; first < tone_count; first += speakers) {
        for (unsigned i = 0; i < speakers && first + i < tone_count; ++i)
            if (tones[first + i])
                ok &= play(i, tones[first + i], tone_level, 0);
        lot = work(tone_ms);
        end_all();
        work(before_ms);
    }
    ok &= play(0, swing_hz, swing_level, 0) & play(0, swing_hz, swing_level, 0);
    ok &= play(0, heard_hz, heard_level, 0) & play(1, heard_hz, heard_level / 3, 0);
    swing = work(swing_ms);
    end_all();
    work(before_ms);
    ok &= play(0, swing_hz, swing_level, 1);
    cut = work(cut_ms);
    end_all();
    after = work(after_ms);
    IDirectSound_Release(device);
    if (!ok) {
        printf("FAIL no buffer\n");
        return 1;
    }
    printf("DEEP %u %u %u %u %u\n", lot, swing, cut, before, after);
    printf("DONE\n");
    return 0;
}
