/* Reads a sound's frames out of its bytes: whole samples of 8 or 16 bits, or
   the game's packed form, blocks of 64 frames that each can be read alone
   (docs/mixing.md, "Samples and pitch"). A frame comes out as a left and a
   right sample of 16 bits, twice the same one for a sound of one channel. */
#include "state.h"
#include "bytes.h"

/* The sizes of the steps, and how a code moves the index into them, from the
   public recommendation for this packed form. */
static const int steps[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
    598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707,
    1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635,
    13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};
static const int adjust[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

/* Returns true if the mixer can read this mono or stereo format.
   It accepts 8-bit or 16-bit PCM and the game's 4-bit packed samples.
   A packed block has 36 bytes per channel, 4 for the header and 32 for codes. */
int sound_format_supported(const struct sound_format *format)
{
    const WAVEFORMATEX *w = &format->wave;
    if ((w->nChannels != 1 && w->nChannels != 2) || !w->nSamplesPerSec)
        return 0;
    if (w->wFormatTag == WAVE_FORMAT_PCM)
        return (w->wBitsPerSample == 8 || w->wBitsPerSample == 16) &&
               w->nBlockAlign >= w->nChannels * (w->wBitsPerSample / 8);
    return w->wFormatTag == WAVE_FORMAT_XBOX_ADPCM && w->wBitsPerSample == 4 &&
           format->samples_per_block == sound_packed_frames && w->nBlockAlign == 36 * w->nChannels;
}

/* DATA with the number of its frames, which is 0 for a format that is not
   supported. A packed block that is cut short counts with the frames whose
   codes are there for every channel. */
struct sound_span sound_span(const struct sound_format *format, const BYTE *data, DWORD bytes)
{
    struct sound_span span = {data, bytes, 0};
    if (!data || !sound_format_supported(format))
        return span;
    unsigned align = format->wave.nBlockAlign;
    if (!format->samples_per_block) {
        span.frames = bytes / align;
        return span;
    }
    unsigned group = 4 * format->wave.nChannels;
    unsigned tail = bytes % align;
    span.frames = (uint64_t)(bytes / align) * format->samples_per_block;
    if (tail >= group) {
        /* The channels take turns by words of four bytes, so in the last group the last channel has the
           fewest. Each byte has two codes, and the header has the first frame. */
        unsigned payload = tail - group;
        unsigned last = payload % group;
        unsigned common = last > group - 4 ? last - (group - 4) : 0;
        unsigned frames = 1 + 8 * (payload / group) + 2 * common;
        span.frames += frames < format->samples_per_block ? frames : format->samples_per_block;
    }
    return span;
}

/* One code of four bits: moves VALUE, the sample, by a part of the present
   step, and INDEX to the next step. */
#define DECODE_CODE(value, index, code) do { \
    int step_ = steps[index]; /* positive: a shift is its division */ \
    int delta_ = (step_ >> 3) + ((code) & 4 ? step_ : 0) + ((code) & 2 ? step_ >> 1 : 0) + \
                 ((code) & 1 ? step_ >> 2 : 0); \
    value += (code) & 8 ? -delta_ : delta_; \
    if (value > 32767) value = 32767; \
    if (value < -32768) value = -32768; \
    index += adjust[(code) & 7]; \
    if (index > 88) index = 88; \
    if (index < 0) index = 0; \
} while (0)

/* Unpacks the first COUNT frames of the block at DATA. A channel's header has
   its first sample and the index of its first step. Then the channels take
   turns by words of four bytes, eight codes each, the low half of a byte
   first. */
static void decode_block(const BYTE *data, unsigned channels, unsigned count, struct sound_block *block)
{
    unsigned whole = (count - 1) / 8;
    for (unsigned ch = 0; ch < channels; ++ch) {
        int value = (int16_t)sound_le16(data + 4 * ch);
        int index = data[4 * ch + 2];
        if (index > 88)
            index = 88;
        block->sample[0][ch] = value;
        const BYTE *word = data + 4 * (channels + ch);
        unsigned i = 1, codes = 0;
        for (unsigned k = 0; k < 8 * whole; ++k, ++i, codes >>= 4) {
            if (!(k & 7)) {
                codes = sound_le32(word);
                word += 4 * channels;
            }
            DECODE_CODE(value, index, codes & 15);
            block->sample[i][ch] = value;
        }
        /* The codes of the last word: seven in a whole block. In one that is cut short the word may have fewer
           than four bytes, and only those that hold a code are read. */
        codes = count == sound_packed_frames ? sound_le32(word) : 0;
        for (unsigned n = 0; i < count; ++n, ++i) {
            unsigned code = count == sound_packed_frames ? (codes >> (4 * n)) & 15
                                                         : (word[n / 2] >> (4 * (n % 2))) & 15;
            DECODE_CODE(value, index, code);
            block->sample[i][ch] = value;
        }
    }
    block->data = data;
    block->count = count;
}

/* COUNT frames from OFFSET on out of one packed block, which has REMAINING
   frames of the sound from OFFSET on. BLOCK keeps the block that was unpacked
   last. The mixer often needs only the first frame of the next one, for the
   line between two samples. That one is in the header, so the block that
   plays stays unpacked. Inline, so that a frame which is there costs no call. */
static inline __attribute__((always_inline))
void read_block(const BYTE *data, unsigned channels, unsigned per_block, uint64_t remaining,
                unsigned offset, unsigned count, struct sound_block *block, int16_t (*out)[2])
{
    unsigned last = channels - 1;
    if (!offset && count == 1 && block->data != data) {
        out[0][0] = (int16_t)sound_le16(data);
        out[0][1] = (int16_t)sound_le16(data + 4 * last);
    } else {
        uint64_t available = remaining + offset;
        unsigned size = available < per_block ? (unsigned)available : per_block;
        if (block->data != data || block->count != size)
            decode_block(data, channels, size, block);
        for (unsigned j = 0; j < count; ++j) {
            out[j][0] = block->sample[offset + j][0];
            out[j][1] = block->sample[offset + j][last];
        }
    }
}

/* Whole samples. Those of 8 bits are unsigned. */
static inline void read_pcm(const struct sound_format *format, const BYTE *data, unsigned count, int16_t (*out)[2])
{
    unsigned align = format->wave.nBlockAlign, last = format->wave.nChannels - 1;
    if (format->wave.wBitsPerSample == 8) {
        for (unsigned j = 0; j < count; ++j, data += align) {
            out[j][0] = ((int)data[0] - 128) * 256;
            out[j][1] = ((int)data[last] - 128) * 256;
        }
    } else {
        for (unsigned j = 0; j < count; ++j, data += align) {
            out[j][0] = (int16_t)sound_le16(data);
            out[j][1] = (int16_t)sound_le16(data + 2 * last);
        }
    }
}

/* One frame, silent past the span's end. */
void sound_sample(const struct sound_format *format, const struct sound_span *span,
                  uint64_t frame, struct sound_block *block, int16_t out[2])
{
    unsigned channels = format->wave.nChannels;
    if (frame >= span->frames) {
        out[0] = out[1] = 0;
        return;
    }
    if (format->samples_per_block) {
        /* in 32 bits where the frame fits, as it does for all that a 32-bit program can hold: it calls a
           library for a division of 64 bits */
        unsigned per_block = format->samples_per_block, offset;
        uint64_t index;
        if (frame >> 32) {
            offset = frame % per_block;
            index = frame / per_block;
        } else if (per_block == 64) {
            offset = (unsigned)frame & 63;
            index = (unsigned)frame >> 6;
        } else {
            offset = (unsigned)frame % per_block;
            index = (unsigned)frame / per_block;
        }
        const BYTE *data = span->data + (size_t)index * format->wave.nBlockAlign;
        read_block(data, channels, per_block, span->frames - frame, offset, 1, block, (int16_t (*)[2])out);
    } else {
        read_pcm(format, span->data + (size_t)frame * format->wave.nBlockAlign, 1, (int16_t (*)[2])out);
    }
}

/* COUNT frames from FIRST on, all of them inside the span. */
void sound_samples(const struct sound_format *format, const struct sound_span *span, uint64_t first,
                   unsigned count, struct sound_block *block, int16_t (*out)[2])
{
    unsigned channels = format->wave.nChannels, align = format->wave.nBlockAlign;
    if (format->samples_per_block) {
        unsigned per_block = format->samples_per_block;
        while (count) {
            unsigned offset = (unsigned)(first % per_block);
            unsigned n = per_block - offset < count ? per_block - offset : count;
            const BYTE *data = span->data + (size_t)(first / per_block) * align;
            read_block(data, channels, per_block, span->frames - first, offset, n, block, out);
            out += n;
            first += n;
            count -= n;
        }
    } else {
        read_pcm(format, span->data + (size_t)first * align, count, out);
    }
}
