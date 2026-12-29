/* The frames that samples.c reads out of a sound, against numbers worked out by hand:
   whole samples of 8 and 16 bits, and the packed form, for one channel and for two. */
#include "checks.h"

/* Decodes three frames of whole samples. Returns true if the decoder
   reports three frames and both samples of each frame match EXPECTED. */
static bool pcm(unsigned bits, unsigned channels, const BYTE *data, const short *expected)
{
    WORD align = channels * bits / 8;
    WAVEFORMATEX wave = {WAVE_FORMAT_PCM, (WORD)channels, 48000, (DWORD)(48000 * align), align, (WORD)bits, 0};
    short actual[6] = {};
    return test_samples(&wave, data, 3 * align, actual, 3) == 3 && !memcmp(actual, expected, sizeof(actual));
}

/* Checks two packed blocks and a block cut short. The first starts at
   200 with the smallest step. Each byte has two codes, the low half first,
   and a code with its top bit set lowers the sample. The codes raise the
   sample a little, bring it back to 215 and leave it there. The header supplies the first of 64 samples,
   so only 63 codes count. The high four bits of the last byte of the eighth word hold an extra code
   that the decoder must ignore.

   The second block starts anew at 32,000 with the largest step, so its
   first code would go past the largest sample. The right channel does
   the same downwards from -300 and -32,000. */
static void compressed(unsigned channels)
{
    enum { rate = 44100, blocks_per_second = rate / adpcm_frames_per_block, blocks = 2, word_bytes = 4, code_words = 8,
           total_frames = blocks * adpcm_frames_per_block, step_index_offset = sizeof(short), last_step_index = 88 };
    unsigned word_stride = word_bytes * channels;
    WORD align = adpcm_bytes_per_channel * channels;
    XBOXADPCMWAVEFORMAT format = {{WAVE_FORMAT_XBOX_ADPCM, (WORD)channels, rate,
                                   (DWORD)(align * blocks_per_second), align, 4, sizeof(WORD)}, adpcm_frames_per_block};
    BYTE data[blocks * 2 * adpcm_bytes_per_channel] = {};
    for (unsigned ch = 0; ch < channels; ++ch) {
        short initial = ch ? -300 : 200, next = ch ? -32000 : 32000;
        memcpy(data + ch * word_bytes, &initial, sizeof(initial));
        memcpy(data + align + ch * word_bytes, &next, sizeof(next));
        data[align + ch * word_bytes + step_index_offset] = last_step_index;
        BYTE *word = data + word_bytes * (channels + ch);
        word[0] = ch ? 0xa9 : 0x21;
        word[1] = ch ? 0xcb : 0x43;
        word[2] = word[3] = ch ? 0x88 : 0;
        word[word_stride] = ch ? 0x11 : 0x99;
        BYTE *last_word = word + (code_words - 1) * word_stride;
        last_word[word_bytes - 1] = 0xf0;
        word[align] = ch ? 0xff : 0x77;
    }
    short samples[total_frames][2];
    DWORD frames = test_samples(&format.wfx, data, blocks * align, samples[0], total_frames);
    const short rise[] = {0, 1, 4, 8, 15, 16, 17, 17, 17, 16, 15};
    enum { last_rise = sizeof(rise) / sizeof(rise[0]) - 1 };
    bool correct = frames == total_frames;
    for (int i = 0; i < adpcm_frames_per_block; ++i) {
        short offset = rise[i < last_rise ? i : last_rise];
        correct = correct && samples[i][0] == 200 + offset &&
                  samples[i][1] == (channels == 1 ? 200 + offset : -300 - offset);
    }
    CHECK(test.block_samples, correct);
    CHECK(test.block_restart, samples[adpcm_frames_per_block][0] == 32000 &&
          samples[adpcm_frames_per_block + 1][0] == 32767 &&
          samples[adpcm_frames_per_block][1] == (channels == 1 ? 32000 : -32000) &&
          samples[adpcm_frames_per_block + 1][1] == (channels == 1 ? 32767 : -32768));
    /* a block cut short: no whole header, no code of the last channel, and two bytes of them */
    CHECK(test.block_tail, test_samples(&format.wfx, data, word_stride - 1, samples[0], total_frames) == 0 &&
          test_samples(&format.wfx, data, 2 * word_stride - word_bytes, samples[0], total_frames) == 1 &&
          test_samples(&format.wfx, data, 2 * word_stride - 2, samples[0], total_frames) == 5);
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
