/* Reads a sound's frames out of its bytes: whole samples of 8 or 16 bits, or
   the game's packed form, blocks of 64 frames that each can be read alone
   (docs/mixing.md, "Samples and pitch"). A frame comes out as a left and a
   right sample of 16 bits, twice the same one for a sound of one channel. */
#include "state.h"
#include "bytes.h"
#include "lanes.h"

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
    struct sound_span span = {data, bytes, 0, NULL};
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
   BLOCK keeps the last block unpacked. A single-frame read at the start
   of another block reads the header so the current block stays unpacked.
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

/* How many source frames are read at a time. A fast voice needs more
   for a block and reads again on the way. */
enum { source_chunk = 512 };

/* Read a chunk around the requested positions. Three earlier frames
   and four later ones complete the curve at either edge. For a loop
   FIRST and LAST count on past the end. Read the rest of this turn and
   enough of the next to have one whole turn in hand. A very short loop
   can fill the rest of the chunk by copying it. */
static void source_frames(const struct sound_format *format, struct sound_player *player,
                          const struct sound_span *span, const struct sound_span *next,
                          uint64_t first, uint64_t last, int16_t (*out)[2])
{
    unsigned count = last - first < source_chunk ? (unsigned)(last - first) + 8 : source_chunk + 7;
    if (next == span) {
        if (first < 3)
            first += 3 * span->frames;
        first -= 3;
        if (first >= span->frames)
            first %= span->frames;
    } else if (first < 3) {
        unsigned past = 3 - (unsigned)first;
        memcpy(out, player->past + first, past * sizeof(*out));
        out += past;
        count -= past;
        first = 0;
    } else {
        first -= 3;
    }
    uint64_t inside = span->frames - first;
    unsigned own = inside < count ? (unsigned)inside : count;
    sound_samples(format, span, first, own, &player->block, out);
    if (own == count)
        return;
    if (next == span) {
        unsigned more = count - own;
        if (more > first)
            more = (unsigned)first;
        if (more)
            sound_samples(format, span, 0, more, &player->block, out + own);
        for (unsigned filled = own + more; filled < count; ) {
            unsigned copy = count - filled < filled ? count - filled : filled;
            memcpy(out + filled, out, copy * sizeof(*out));
            filled += copy;
        }
    } else {
        for (; next && own < count; next = next->following) {
            unsigned n = next->frames < count - own ? (unsigned)next->frames : count - own;
            if (n)
                sound_samples(format, next, 0, n, &player->block, out + own);
            own += n;
        }
        memset(out + own, 0, (count - own) * sizeof(*out));
    }
}

/* Lagrange weights for nodes -3 through 4, rounded individually as on
   the console. Build once under the device lock, including both ends. */
enum { places = 960, spacing = frame_unit / places };
typedef float four __attribute__((vector_size(16)));
static four weights[places + 1];

static void prepare_weights(void)
{
    for (int i = 0; i <= places; ++i) {
        double x = 3 + (double)i / places;
        for (int j = 0; j < 4; ++j) {
            double w = 65536;
            for (int k = 0; k < 8; ++k)
                if (k != j)
                    w *= (x - k) / (j - k);
            weights[i][j] = floor(w + .5) / 65536;
        }
    }
}

struct curve { four first, last; };

/* The last four weights are the first four at the reflected position,
   in reverse order. Between rows take a straight line in each weight.
   ON_GRID means FRACTION already counts whole rows. */
static inline struct curve weights_at(unsigned fraction, int on_grid)
{
    unsigned row = on_grid ? fraction : fraction / spacing;
    four first = weights[row], last = weights[places - row];
    if (!on_grid) {
        float t = (int)(fraction % spacing) * (1.0f / spacing);
        first += (weights[row + 1] - first) * t;
        last += (weights[places - row - 1] - last) * t;
    }
    return (struct curve){first, __builtin_shufflevector(last, last, 3, 2, 1, 0)};
}

/* Multiply four neighbors at once and add the two halves. */
static inline four mono_taps(const float *source, unsigned fraction, int on_grid)
{
    struct curve w = weights_at(fraction, on_grid);
    four a, b;
    memcpy(&a, source, sizeof(a));
    memcpy(&b, source + 4, sizeof(b));
    return a * w.first + b * w.last;
}

/* Finish two sums together, either consecutive mono samples or the
   two sides of a stereo frame. Add in the same order in both cases. */
static inline lanes finish_pair(four a, four b)
{
    four pair = __builtin_shufflevector(a, b, 0, 1, 4, 5) + __builtin_shufflevector(a, b, 2, 3, 6, 7);
    return (lanes){pair[0] + pair[1], pair[2] + pair[3]};
}

/* When a mono block fits the chunk, sum the odd and even
   taps of two consecutive frames in parallel. At common rates
   such as 22,050 and 44,100 Hz we can count in whole rows.
   Inlining lets the compiler omit interpolation between rows at those rates. */
static inline __attribute__((always_inline))
void resample_mono(const float *source, struct sound_pair *samples, unsigned frames,
                   unsigned whole, unsigned part, unsigned fraction, int on_grid)
{
    unsigned unit = on_grid ? places : frame_unit;
    unsigned i = 0, k = 0;
    for (; i + 1 < frames; i += 2) {
        four a = mono_taps(source + k, fraction, on_grid);
        fraction += part;
        k += whole + (fraction >= unit);
        fraction -= fraction >= unit ? unit : 0;
        four b = mono_taps(source + k, fraction, on_grid);
        fraction += part;
        k += whole + (fraction >= unit);
        fraction -= fraction >= unit ? unit : 0;
        lanes pair = finish_pair(a, b);
        samples[i] = (struct sound_pair){pair[0], pair[0]};
        samples[i + 1] = (struct sound_pair){pair[1], pair[1]};
    }
    if (i < frames) {
        four a = mono_taps(source + k, fraction, on_grid);
        lanes_to(samples + i, finish_pair(a, a));
    }
}

/* Fill the output block at the player's pitch. sound_mix_span has
   already limited FRAMES to the duration of this span or loop. */
void sound_resample(const struct sound_format *format, struct sound_player *player,
                    const struct sound_span *span, const struct sound_span *next,
                    struct sound_pair *samples, unsigned frames)
{
    /* Read a chunk of source frames ahead and refill it when K reaches
       its end. A fast voice may need several chunks for one output block.
       This saves a call per output frame and a test the processor cannot
       predict well, whether the source advances to another frame.
       Keep the source position as K whole frames from BASE plus a
       FRACTION. Computing it anew takes a 64-bit division each time,
       which calls a library on a 32-bit host. */
    uint64_t base = player->phase / frame_unit;
    uint64_t last = (player->phase + (uint64_t)(frames - 1) * player->step) / frame_unit;
    unsigned whole = (unsigned)(player->step / frame_unit);
    unsigned fraction = (unsigned)(player->phase % frame_unit), part = (unsigned)(player->step % frame_unit);
    int16_t source[source_chunk + 7][2];

    /* At the output's own rate a voice that is on a frame stays on one,
       and its samples can be copied. */
    if (player->step == frame_unit && !fraction && frames <= source_chunk) {
        source_frames(format, player, span, next, base, last, source);
        for (unsigned i = 0; i < frames; ++i)
            samples[i] = (struct sound_pair){source[i + 3][0], source[i + 3][1]};
        return;
    }
    if (!weights[0][3])
        prepare_weights();
    if (format->wave.nChannels == 1 && last - base < source_chunk) {
        /* Convert each sample once for all the curves that share it.
           Inside a span of ordinary 16-bit PCM, read straight into floats. */
        float mono[source_chunk + 7];
        unsigned n = (unsigned)(last - base) + 8;
        if (format->wave.nBlockAlign == 2 && format->wave.wBitsPerSample == 16 &&
            base >= 3 && last + 4 < span->frames) {
            const BYTE *data = span->data + (base - 3) * 2;
            for (unsigned j = 0; j < n; ++j)
                mono[j] = (int16_t)sound_le16(data + 2 * j);
        } else {
            source_frames(format, player, span, next, base, last, source);
            for (unsigned j = 0; j < n; ++j)
                mono[j] = source[j][0];
        }
        if (!(fraction % spacing) && !(part % spacing))
            resample_mono(mono, samples, frames, whole, part / spacing, fraction / spacing, 1);
        else
            resample_mono(mono, samples, frames, whole, part, fraction, 0);
        return;
    }
    source_frames(format, player, span, next, base, last, source);
    unsigned k = 0;
    for (unsigned i = 0; i < frames; ++i) {
        if (k >= source_chunk) {
            base += k;
            k = 0;
            source_frames(format, player, span, next, base, last, source);
        }
        /* A mono frame holds two copies of its sample. Take the high half
           of each word and multiply four neighbors at once. For stereo the
           low half holds the left sample. Both sides share the weights. */
        typedef int words __attribute__((vector_size(16)));
        typedef unsigned bits __attribute__((vector_size(16)));
        struct curve w = weights_at(fraction, 0);
        words a, b;
        memcpy(&a, source + k, sizeof(a));
        memcpy(&b, source + k + 4, sizeof(b));
        words x = (words)((bits)a << 16), y = (words)((bits)b << 16);
        four left = __builtin_convertvector(x >> 16, four) * w.first + __builtin_convertvector(y >> 16, four) * w.last;
        four right = __builtin_convertvector(a >> 16, four) * w.first + __builtin_convertvector(b >> 16, four) * w.last;
        lanes_to(samples + i, finish_pair(left, right));
        fraction += part;
        unsigned carry = fraction >= frame_unit;
        fraction -= carry ? frame_unit : 0;
        k += whole + carry;
    }
}
