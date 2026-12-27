/* The frames that samples.c reads out of a sound, against numbers worked out by
   hand: whole samples of 8 and 16 bits, and the packed form, for one channel
   and for two. */
#include "checks.h"

/* Three frames of whole samples, each as a left and a right one. */
static bool pcm(unsigned bits, unsigned channels, const BYTE *data, const short *expected)
{
    WORD align = channels * bits / 8;
    WAVEFORMATEX wave = {WAVE_FORMAT_PCM, (WORD)channels, 48000, (DWORD)(48000 * align), align, (WORD)bits, 0};
    short actual[6] = {};
    return test_samples(&wave, data, 3 * align, actual, 3) == 3 && !memcmp(actual, expected, sizeof(actual));
}

/* Checks two packed blocks and a block cut short. The first starts at
   200 with the smallest step. Its codes raise the sample a little, bring
   it back to 215 and leave it there. The header supplies the first of
   64 samples, so only 63 codes count. The high four bits of the last
   byte of the eighth word hold an extra code that the decoder must ignore.

   The second block starts anew at 32,000 with the largest step, so its
   first code would go past the largest sample. The right channel does
   the same downwards from -300 and -32,000. */
static void compressed(unsigned channels)
{
    WORD align = 36 * channels;
    XBOXADPCMWAVEFORMAT format = {{WAVE_FORMAT_XBOX_ADPCM, (WORD)channels, 44100,
                                   (DWORD)(align * 689), align, 4, 2}, 64};
    BYTE data[144] = {};
    for (unsigned ch = 0; ch < channels; ++ch) {
        short initial = ch ? -300 : 200, next = ch ? -32000 : 32000;
        memcpy(data + ch * 4, &initial, 2);
        memcpy(data + align + ch * 4, &next, 2);
        data[align + ch * 4 + 2] = 88;
        BYTE *word = data + 4 * (channels + ch);
        word[0] = ch ? 0xa9 : 0x21;
        word[1] = ch ? 0xcb : 0x43;
        word[2] = word[3] = ch ? 0x88 : 0;
        word[4 * channels] = ch ? 0x11 : 0x99;
        word[28 * channels + 3] = 0xf0;
        word[align] = ch ? 0xff : 0x77;
    }
    short samples[128][2];
    DWORD frames = test_samples(&format.wfx, data, 2 * align, samples[0], 128);
    short rise[] = {0, 1, 4, 8, 15, 16, 17, 17, 17, 16, 15};
    bool correct = frames == 128;
    for (int i = 0; i < 64; ++i) {
        short offset = rise[i < 11 ? i : 10];
        correct = correct && samples[i][0] == 200 + offset &&
                  samples[i][1] == (channels == 1 ? 200 + offset : -300 - offset);
    }
    CHECK(test.block_samples, correct);
    CHECK(test.block_restart, samples[64][0] == 32000 && samples[65][0] == 32767 &&
          samples[64][1] == (channels == 1 ? 32000 : -32000) &&
          samples[65][1] == (channels == 1 ? 32767 : -32768));
    /* a block cut short: no whole header, no code of the last channel, and two bytes of them */
    CHECK(test.block_tail, test_samples(&format.wfx, data, channels * 4 - 1, samples[0], 128) == 0 &&
          test_samples(&format.wfx, data, channels * 8 - 4, samples[0], 128) == 1 &&
          test_samples(&format.wfx, data, channels * 8 - 2, samples[0], 128) == 5);
}

int main()
{
    BYTE eight[] = {0, 255, 128, 127, 1, 254};
    short mono8[] = {-32768, -32768, 32512, 32512, 0, 0};
    short stereo8[] = {-32768, 32512, 0, -256, -32512, 32256};
    CHECK(test.pcm8_mono, pcm(8, 1, eight, mono8));
    CHECK(test.pcm8_stereo, pcm(8, 2, eight, stereo8));
    BYTE sixteen[] = {1, 0x80, 0x34, 0x12, 0xff, 0xff, 0, 0x80, 0xff, 0x7f, 0, 0};
    short mono16[] = {-32767, -32767, 4660, 4660, -1, -1};
    short stereo16[] = {-32767, 4660, -1, -32768, 32767, 0};
    CHECK(test.pcm16_mono, pcm(16, 1, sixteen, mono16));
    CHECK(test.pcm16_stereo, pcm(16, 2, sixteen, stereo16));
    compressed(1);
    compressed(2);
    return finish();
}
