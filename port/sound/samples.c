/* Read PCM frames and the game's independently decodable four-bit blocks. */
#include "state.h"

/* Quantizer steps and index adjustments from the public IMA recommendation. */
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

static int signed_word(const BYTE *data)
{
    unsigned value = data[0] | (unsigned)data[1] << 8;
    return (int)value - ((value & 0x8000) ? 65536 : 0);
}

int sound_format_supported(const struct sound_format *format)
{
    const WAVEFORMATEX *w = &format->wave;
    if ((w->nChannels != 1 && w->nChannels != 2) || !w->nSamplesPerSec)
        return 0;
    if (w->wFormatTag == WAVE_FORMAT_PCM)
        return (w->wBitsPerSample == 8 || w->wBitsPerSample == 16) &&
               w->nBlockAlign >= w->nChannels * (w->wBitsPerSample / 8);
    return w->wFormatTag == WAVE_FORMAT_XBOX_ADPCM && w->wBitsPerSample == 4 &&
           format->samples_per_block == 64 && w->nBlockAlign == 36 * w->nChannels;
}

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
        /* Each channel needs its header and its share of each four-byte word. */
        unsigned payload = tail - group;
        unsigned last = payload % group;
        unsigned common = last > group - 4 ? last - (group - 4) : 0;
        unsigned frames = 1 + 8 * (payload / group) + 2 * common;
        span.frames += frames < format->samples_per_block ? frames : format->samples_per_block;
    }
    return span;
}

/* One code: the predictor and step index after it, as the public
   recommendation gives them. */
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

static unsigned word_codes(const BYTE *word)
{
    return word[0] | (unsigned)word[1] << 8 | (unsigned)word[2] << 16 | (unsigned)word[3] << 24;
}

/* After the headers each channel has eight codes in a four-byte word, the
   channels' words taking turns, the low half of each byte first. Each
   channel's whole words are read at once (eight codes, low four bits
   first) in one loop over all of their codes; only the last word of a
   partial block is read byte by byte, as far as its codes go. Every value
   is the one the recommendation's steps give, code by code. (It read each
   code's byte and tested the count for every code, and at -O1 the 32-bit
   host kept the loop's values on the stack.) */
static void decode_block(const BYTE *data, unsigned channels, unsigned count, struct sound_block *block)
{
    unsigned whole = (count - 1) / 8;
    for (unsigned ch = 0; ch < channels; ++ch) {
        int value = signed_word(data + 4 * ch);
        int index = data[4 * ch + 2];
        if (index > 88)
            index = 88;
        block->sample[0][ch] = value;
        const BYTE *word = data + 4 * (channels + ch);
        unsigned i = 1, codes = 0;
        for (unsigned k = 0; k < 8 * whole; ++k, ++i, codes >>= 4) {
            if (!(k & 7)) {
                codes = word_codes(word);
                word += 4 * channels;
            }
            DECODE_CODE(value, index, codes & 15);
            block->sample[i][ch] = value;
        }
        /* the codes left (seven of a whole block's last word): a whole
           block's word is read at once, a partial block's only as far as
           its codes go */
        codes = count == 64 ? word_codes(word) : 0;
        for (unsigned n = 0; i < count; ++n, ++i) {
            unsigned code = count == 64 ? (codes >> (4 * n)) & 15 : (word[n / 2] >> (4 * (n % 2))) & 15;
            DECODE_CODE(value, index, code);
            block->sample[i][ch] = value;
        }
    }
    block->data = data;
    block->count = count;
}

void sound_sample(const struct sound_format *format, const struct sound_span *span,
                  uint64_t frame, struct sound_block *block, int16_t out[2])
{
    unsigned channels = format->wave.nChannels;
    if (frame >= span->frames) {
        out[0] = out[1] = 0;
        return;
    }
    if (format->samples_per_block) {
        /* 32-bit arithmetic where the frame fits (every span a 32-bit
           process holds): a 64-bit division is a library call there. */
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
        if (!offset && block->data != data) {
            /* A block's first frame is its header's predictor: read it
               without decoding, so interpolating across a block boundary
               keeps the block in hand (both used to be decoded again for
               every output frame there). */
            out[0] = (int16_t)signed_word(data);
            out[1] = (int16_t)signed_word(data + 4 * (channels - 1));
            return;
        }
        uint64_t available = span->frames - frame + offset;
        unsigned count = available < per_block ? (unsigned)available : per_block;
        if (block->data != data || block->count != count)
            decode_block(data, channels, count, block);
        out[0] = block->sample[offset][0];
        out[1] = block->sample[offset][channels - 1];
    } else {
        const BYTE *data = span->data + (size_t)frame * format->wave.nBlockAlign;
        if (format->wave.wBitsPerSample == 8) {
            out[0] = ((int)data[0] - 128) * 256;
            out[1] = ((int)data[channels - 1] - 128) * 256;
        } else {
            out[0] = signed_word(data);
            out[1] = signed_word(data + 2 * (channels - 1));
        }
    }
}

/* COUNT frames from FIRST, all inside the span: the values sound_sample
   gives one at a time (a block's samples depend only on its bytes), for
   the mixer's span reading, which takes them all at once. A four-bit
   block is decoded once for all of its frames read here, and a block of
   which only the first frame is read is read from its header. */
void sound_samples(const struct sound_format *format, const struct sound_span *span, uint64_t first,
                   unsigned count, struct sound_block *block, int16_t (*out)[2])
{
    unsigned channels = format->wave.nChannels, align = format->wave.nBlockAlign, last = channels - 1;
    if (format->samples_per_block) {
        unsigned per_block = format->samples_per_block;
        while (count) {
            unsigned offset = (unsigned)(first % per_block);
            unsigned n = per_block - offset < count ? per_block - offset : count;
            const BYTE *data = span->data + (size_t)(first / per_block) * align;
            if (!offset && n == 1 && block->data != data) {
                out[0][0] = (int16_t)signed_word(data);
                out[0][1] = (int16_t)signed_word(data + 4 * last);
            } else {
                uint64_t available = span->frames - first + offset;
                unsigned size = available < per_block ? (unsigned)available : per_block;
                if (block->data != data || block->count != size)
                    decode_block(data, channels, size, block);
                for (unsigned j = 0; j < n; ++j) {
                    out[j][0] = block->sample[offset + j][0];
                    out[j][1] = block->sample[offset + j][last];
                }
            }
            out += n;
            first += n;
            count -= n;
        }
    } else {
        const BYTE *data = span->data + (size_t)first * align;
        if (format->wave.wBitsPerSample == 8) {
            for (unsigned j = 0; j < count; ++j, data += align) {
                out[j][0] = ((int)data[0] - 128) * 256;
                out[j][1] = ((int)data[last] - 128) * 256;
            }
        } else {
            for (unsigned j = 0; j < count; ++j, data += align) {
                out[j][0] = (int16_t)signed_word(data);
                out[j][1] = (int16_t)signed_word(data + 2 * last);
            }
        }
    }
}
