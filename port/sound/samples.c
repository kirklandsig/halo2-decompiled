/* Reads a sound's frames out of its bytes: whole samples of 8 or 16 bits, or
   the game's packed form, blocks of 64 frames that each can be read alone
   (docs/mixing.md, "Samples and pitch"). A frame comes out as a left and a
   right sample of 16 bits, twice the same one for a sound of one channel. */
#include "state.h"
#include "bytes.h"

/* The sizes of the steps, and how a code moves the index into them, from the
   public recommendation for this packed form. */
static const int steps[] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
    598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707,
    1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635,
    13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};
enum { packed_bytes_per_channel = 36, last_step_index = sizeof(steps) / sizeof(steps[0]) - 1,
       step_index_offset = sizeof(int16_t) };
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
           format->samples_per_block == sound_packed_frames && w->nBlockAlign == packed_bytes_per_channel * w->nChannels;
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

/* Decode one four-bit code into the next sample and step index.
   The step is positive, so each shift divides it, dropping the fraction. */
static inline __attribute__((always_inline))
void decode_code(int *value, int *index, unsigned code)
{
    int step = steps[*index];
    int delta = (step >> 3) + (code & 4 ? step : 0) + (code & 2 ? step >> 1 : 0) + (code & 1 ? step >> 2 : 0);
    *value += code & 8 ? -delta : delta;
    if (*value > 32767)
        *value = 32767;
    if (*value < -32768)
        *value = -32768;
    *index += adjust[code & 7];
    if (*index > last_step_index)
        *index = last_step_index;
    if (*index < 0)
        *index = 0;
}

/* Unpacks the first COUNT frames of the block at DATA. A channel's header has
   its first sample and the index of its first step. Then the channels take
   turns by words of four bytes, eight codes each, the low half of a byte
   first. */
static void decode_block(const BYTE *data, unsigned channels, unsigned count, struct sound_block *block)
{
    unsigned whole = (count - 1) / 8;
    for (unsigned ch = 0; ch < channels; ++ch) {
        int value = (int16_t)sound_le16(data + 4 * ch);
        int index = data[4 * ch + step_index_offset];
        if (index > last_step_index)
            index = last_step_index;
        block->sample[0][ch] = value;
        const BYTE *word = data + 4 * (channels + ch);
        unsigned i = 1, codes = 0;
        for (unsigned k = 0; k < 8 * whole; ++k, ++i, codes >>= 4) {
            if (!(k & 7)) {
                codes = sound_le32(word);
                word += 4 * channels;
            }
            decode_code(&value, &index, codes & 15);
            block->sample[i][ch] = value;
        }
        /* The codes of the last word: seven in a whole block. In one that is cut short the word may have fewer
           than four bytes, and only those that hold a code are read. */
        codes = count == sound_packed_frames ? sound_le32(word) : 0;
        for (unsigned n = 0; i < count; ++n, ++i) {
            unsigned code = count == sound_packed_frames ? (codes >> (4 * n)) & 15
                                                         : (word[n / 2] >> (4 * (n % 2))) & 15;
            decode_code(&value, &index, code);
            block->sample[i][ch] = value;
        }
    }
    block->data = data;
    block->count = count;
}

/* Reads COUNT frames starting at OFFSET within one packed block.
   REMAINING counts frames from that position to the end of the span.
   BLOCK keeps the last block unpacked. The mixer often needs just the
   first frame of the next block to interpolate between two samples.
   Read that frame from the header so the current block stays unpacked.
   Inline this function so a frame already in BLOCK costs no call. */
static inline __attribute__((always_inline))
void read_block(const BYTE *data, unsigned channels, uint64_t remaining,
                unsigned offset, unsigned count, struct sound_block *block, int16_t (*out)[2])
{
    unsigned last = channels - 1;
    if (!offset && count == 1 && block->data != data) {
        out[0][0] = (int16_t)sound_le16(data);
        out[0][1] = (int16_t)sound_le16(data + 4 * last);
    } else {
        uint64_t available = remaining + offset;
        unsigned size = available < sound_packed_frames ? (unsigned)available : sound_packed_frames;
        if (block->data != data || block->count != size)
            decode_block(data, channels, size, block);
        for (unsigned j = 0; j < count; ++j) {
            out[j][0] = block->sample[offset + j][0];
            out[j][1] = block->sample[offset + j][last];
        }
    }
}

/* Reads COUNT frames of PCM into OUT as pairs of signed 16-bit samples.
   The 8-bit samples are unsigned, so subtract their midpoint before
   scaling them up. For mono, copy the same sample to both sides. */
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

/* COUNT frames from FIRST on, all of them inside the span. */
static inline __attribute__((always_inline))
void read_frames(const struct sound_format *format, const struct sound_span *span, uint64_t first,
                 unsigned count, struct sound_block *block, int16_t (*out)[2])
{
    unsigned channels = format->wave.nChannels, align = format->wave.nBlockAlign;
    if (format->samples_per_block) {
        while (count) {
            unsigned offset = (unsigned)(first % sound_packed_frames);
            unsigned n = sound_packed_frames - offset;
            if (n > count)
                n = count;
            const BYTE *data = span->data + (size_t)(first / sound_packed_frames) * align;
            read_block(data, channels, span->frames - first, offset, n, block, out);
            out += n;
            first += n;
            count -= n;
        }
    } else {
        read_pcm(format, span->data + (size_t)first * align, count, out);
    }
}

/* One frame, silent past the span's end. */
void sound_sample(const struct sound_format *format, const struct sound_span *span,
                  uint64_t frame, struct sound_block *block, int16_t out[2])
{
    if (frame >= span->frames) {
        out[0] = out[1] = 0;
        return;
    }
    read_frames(format, span, frame, 1, block, (int16_t (*)[2])out);
}

/* Reads COUNT frames from FIRST on into OUT. All of them must lie inside the
   span: unlike sound_sample, this does not check for the span's end. */
void sound_samples(const struct sound_format *format, const struct sound_span *span, uint64_t first,
                   unsigned count, struct sound_block *block, int16_t (*out)[2])
{
    read_frames(format, span, first, count, block, out);
}
