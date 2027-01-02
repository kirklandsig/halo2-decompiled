/* Holds the mixer's shorter ways against the plain ones, for test.py's "the same samples" (test_same_samples.py).

     same_samples_test sums
     same_samples_test play quiet|asked|mixed

   "sums" runs the loops that add both sides of a frame at once (sums.c) and the same steps one number after the other on
   random blocks. It also compares the filters and resampler with one frame at a time, to the bit.
   It prints PASS or FAIL lines.

   "play" records three streams that feed two placed voices on the test clock. Every 20 ms the test sets the places
   and levels and supplies as many packets as each stream can take while samples remain.
   In between "quiet" makes no call. "asked" makes, at each millisecond, calls that set what
   is set already or that give what counts from the next commit on. They must not mix. Every 7 ms it also asks each stream's
   status, which has to be the one it has once all that is due is mixed. "mixed" mixes at each millisecond. All three
   recordings have to be the same, which test_same_samples.py checks. "asked" prints PASS or FAIL lines too, and for the
   log a line "ASKED <rounds of questions> WITHOUT <rounds that did not mix>".

   Both print DONE at the end. Start at test_sides for the loops and at play for the recordings.
   The test builds this for Windows too. "quiet" has to give the same recording there. */
#include "placed_voice_test.h"
#include "sample_filters_test.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundDoWork, 0);
ENTRY(DirectSoundUseLightHRTF4Channel, 0);
ENTRY(IDirectSound_CreateSoundStream, 16);
ENTRY(IDirectSound_CommitDeferredSettings, 4);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_SetFilter, 8);
ENTRY(IDirectSoundBuffer_SetI3DL2Source, 12);
ENTRY(IDirectSoundBuffer_SetPosition, 20);
ENTRY(IDirectSoundStream_FlushEx, 16);
ENTRY(IDirectSoundStream_Pause, 8);
ENTRY(IDirectSoundStream_SetEG, 8);
ENTRY(IDirectSoundStream_SetFilter, 8);
ENTRY(IDirectSoundStream_SetLFO, 8);
ENTRY(IDirectSoundStream_SetOutputBuffer, 8);
ENTRY(IDirectSoundStream_SetPitch, 8);
ENTRY(IDirectSoundStream_SetVolume, 8);
ENTRY(IDirectSound_Release, 4);

/* Prints the result of one check. test_same_samples.py reads the line and reports it as a check of its own. */
static void tell(const char *name, int pass)
{
    printf("%s %s\n", pass ? "PASS" : "FAIL", name);
}

static uint32_t seed = 0x2545f491;

static uint32_t next(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

/* a number strictly between -SIZE and SIZE */
static double random_number(double size)
{
    return size * ((double)next() / 2147483648.0 - 1);
}

static void random_block(struct sound_pair *block, unsigned frames)
{
    for (unsigned i = 0; i < frames; ++i)
        block[i] = (struct sound_pair){random_number(32768), random_number(32768)};
}

/* ---- the sums ---- */

/* A side's gain: none, one that stays, one on its way, or one that arrives within the block. */
static struct side_gain random_gain(void)
{
    double from = random_number(1), to = random_number(1);
    switch (next() % 5) {
    case 0: return (struct side_gain){0, 0, 0, 0};
    case 1: return (struct side_gain){to, to, 7, 7};
    case 2: return (struct side_gain){0, to, next() % 100, 700};
    case 3: return (struct side_gain){from, 0, 300, 301 + next() % 200};
    default: return (struct side_gain){from, to, next() % 1000, 1300};
    }
}

static void add_plainly(double *sum, double in, const struct side_gain *gain, unsigned frame)
{
    unsigned at = gain->done + frame;
    double back = gain->done < gain->total ? glide_back(at, gain->total, 1.0 / gain->total) : 0;
    if (gain->from != 0 || gain->to != 0)
        *sum += glide_gain(gain->from, gain->to, back) * in;
}

enum { rounds = 20000 };

static void test_sides(void)
{
    static struct sound_pair in[sound_block_frames], sum[sound_block_frames], plain[sound_block_frames];
    unsigned different = 0;
    for (unsigned round = 0; round < rounds; ++round) {
        unsigned frames = 1 + next() % sound_block_frames, passes = 1 + next() % sum_most_passes;
        struct side_gain pass[sum_most_passes][2];
        random_block(in, frames);
        random_block(sum, frames);
        memcpy(plain, sum, sizeof(plain));
        for (unsigned i = 0; i < passes; ++i)
            pass[i][0] = random_gain(), pass[i][1] = random_gain();
        for (unsigned i = 0; i < passes; ++i)
            for (unsigned k = 0; k < frames; ++k) {
                add_plainly(&plain[k].left, in[k].left, &pass[i][0], k);
                add_plainly(&plain[k].right, in[k].right, &pass[i][1], k);
            }
        sound_sum_add_sides(sum, in, frames, pass, passes);
        different += memcmp(sum, plain, sizeof(sum)) != 0;
    }
    tell("one or two gains a side, that stay, glide or arrive, in one go over the samples", !different);
}

static void test_channels(void)
{
    static struct sound_pair in[sound_block_frames], sum[sound_block_frames], plain[sound_block_frames];
    unsigned different = 0;
    for (unsigned round = 0; round < rounds; ++round) {
        unsigned frames = 1 + next() % sound_block_frames;
        enum input_channel ch = next() % input_channel_choices;
        struct side_gain left = random_gain(), right = random_gain();
        right.done = left.done, right.total = left.total;
        struct path_gain gain = {{left.from, right.from}, {left.to, right.to}, left.done, left.total};
        if (left.done >= left.total)
            left.from = left.to, right.from = right.to;
        random_block(in, frames);
        random_block(sum, frames);
        memcpy(plain, sum, sizeof(plain));
        for (unsigned k = 0; k < frames; ++k) {
            add_plainly(&plain[k].left, ch == right_channel ? in[k].right : in[k].left, &left, k);
            add_plainly(&plain[k].right, ch == left_channel ? in[k].left : in[k].right, &right, k);
        }
        sound_sum_add(sum, in, frames, &gain, ch);
        different += memcmp(sum, plain, sizeof(sum)) != 0;
    }
    tell("a gain for both sides, that take their own channel or the same one", !different);
}

/* Check both the output and the history carried to the next block.
   The stereo filter has different coefficients on the two sides.
   The mono filter has two stages. */
static int same_filter(DSFILTERDESC desc, unsigned channels)
{
    struct sound_filter filter = {0};
    struct sound_pair block[sound_block_frames], plain[sound_block_frames];
    sound_filter_apply(&filter, &desc, channels, 0, block, 0);
    struct sound_filter reference = filter;
    for (unsigned frames = 1; frames <= sound_block_frames; ++frames) {
        random_block(block, frames);
        memcpy(plain, block, frames * sizeof(*block));
        for (unsigned stage = 0; stage < reference.stages; ++stage) {
            struct sound_biquad *left = &reference.section[0][stage], *right = &reference.section[1][stage];
            for (unsigned i = 0; i < frames; ++i) {
                double x = plain[i].left, y = plain[i].right;
                double left_change = left->y1 - left->y2, right_change = right->y1 - right->y2;
                plain[i].left = sound_biquad_step(left, x);
                plain[i].right = sound_biquad_step(right, y);
                if (stage || desc.dwMode == DSFILTER_MODE_PARAMEQ) {
                    plain[i].left = x + left->band_gain * left_change;
                    plain[i].right = y + right->band_gain * right_change;
                }
            }
            sound_biquad_settle(left);
            sound_biquad_settle(right);
        }
        sound_filter_apply(&filter, &desc, channels, 0, block, frames);
        if (memcmp(block, plain, frames * sizeof(*block)) ||
            memcmp(filter.section, reference.section, sizeof(filter.section)))
            return 0;
    }
    return 1;
}

/* Evaluate each polynomial separately. The mixer stores just half
   of each row. Here the right half is computed in its own order. */
static double weight_at(int j, double place)
{
    double weight = 65536;
    for (int k = -3; k <= 4; ++k)
        if (k != j)
            weight *= (place - k) / (j - k);
    return floor(weight + .5) / 65536;
}

/* Add the eight products in the order of the mixer's four lanes. */
static double sum_products(float values[8])
{
    for (int stride = 4; stride; stride /= 2)
        for (int i = 0; i < stride; ++i)
            values[i] += values[i + stride];
    return values[0];
}

/* Read eight neighboring frames one at a time for each output frame.
   At nearly four times the output rate, one block has to refill the
   resampler's source chunk. A step can jump over a whole short loop. */
static int same_loop(struct sound_format format, const BYTE *data, unsigned bytes)
{
    struct sound_span span = sound_span(&format, data, bytes);
    struct sound_block cache = {0};
    struct sound_pair block[sound_block_frames], plain[sound_block_frames];
    uint64_t end = span.frames * frame_unit;
    if (!end)
        return 0;
    struct sound_player player = {.phase = end - 1, .step = sound_rate(8191)};
    for (unsigned pass = 0; pass < 3; ++pass) {
        uint64_t phase = player.phase;
        for (unsigned i = 0; i < sound_block_frames; ++i) {
            uint64_t frame = phase / frame_unit;
            enum { places = 960, spacing = frame_unit / places };
            unsigned row = phase % frame_unit / spacing;
            float t = (phase % spacing) * (1.0f / spacing);
            float left[8], right[8];
            for (int j = -3; j <= 4; ++j) {
                int16_t a[2];
                sound_sample(&format, &span, (frame + 3 * span.frames + j) % span.frames, &cache, a);
                float from = weight_at(j, (double)row / places);
                float to = weight_at(j, (double)(row + 1) / places);
                float weight = from + (to - from) * t;
                left[j + 3] = a[0] * weight;
                right[j + 3] = a[1] * weight;
            }
            plain[i] = (struct sound_pair){sum_products(left), sum_products(right)};
            phase = (phase + player.step) % end;
        }
        if (sound_mix_span(&format, &player, &span, &span, block, sound_block_frames) != sound_block_frames ||
            memcmp(block, plain, sizeof(block)) || player.phase % end != phase)
            return 0;
        player.phase = phase;
    }
    return 1;
}

/* Sweep every interval at 16 points against the polynomial evaluated
   at the actual phase. Use full-scale signs for the eight neighbors,
   and measure float rounding separately at the table positions. */
static void curve_error(void)
{
    enum { divisions = 960 * 16, frames = 8 };
    struct sound_format mono = {{WAVE_FORMAT_PCM, 1, 48000, 96000, 2, 16, 0}, 0};
    struct sound_pair samples[sound_block_frames];
    int16_t data[frames] = {32767, -32768, -32768, 32767, -32768, 32767, 32767, 32767};
    struct sound_span span = sound_span(&mono, (const BYTE *)data, sizeof(data));
    struct sound_player player = {.step = frame_unit + frame_unit / divisions};
    double error = 0, rounding = 0;
    for (unsigned start = 0; start < divisions; start += sound_block_frames) {
        sound_mix_span(&mono, &player, &span, &span, samples, sound_block_frames);
        player.phase %= frames * frame_unit;
        for (unsigned i = 0; i < sound_block_frames; ++i) {
            unsigned n = start + i;
            double exact = 0;
            for (int j = -3; j <= 4; ++j)
                exact += data[(n + frames + j) % frames] * weight_at(j, (double)n / divisions);
            double difference = (samples[i].left - exact) / 32768;
            error += difference * difference;
            if (n % 16 == 0)
                rounding += difference * difference;
        }
    }
    printf("CURVE %.2f dB full scale, %.2f dB at table positions\n",
           10 * log10(error / divisions), 10 * log10(rounding / 960));
    tell("eight samples against the polynomial, below -90 dB overall and -130 dB on rows",
         error / divisions < 1e-9 && rounding / 960 < 1e-13);
}

/* Compare an odd-sized mono read with the same channel of a stereo
   read. Start at and just before the first frame needing no history.
   At the mix rate also compare directly with the original integers. */
static int same_mono(void)
{
    enum { length = 512, count = 255 };
    struct sound_format mono = {{WAVE_FORMAT_PCM, 1, 48000, 96000, 2, 16, 0}, 0};
    struct sound_format stereo = {{WAVE_FORMAT_PCM, 2, 48000, 192000, 4, 16, 0}, 0};
    int16_t data[length], pairs[length][2];
    for (unsigned i = 0; i < length; ++i) {
        pairs[i][0] = data[i] = (int16_t)next();
        pairs[i][1] = (int16_t)next();
    }
    struct sound_span one = sound_span(&mono, (const BYTE *)data, sizeof(data));
    struct sound_span two = sound_span(&stereo, (const BYTE *)pairs, sizeof(pairs));
    unsigned steps[] = {frame_unit, 22050 * rate_scale, 44100 * rate_scale, frame_unit + 1};
    for (unsigned j = 0; j < sizeof(steps) / sizeof(*steps); ++j) {
        for (unsigned start = 2; start <= 3; ++start) {
            struct sound_player a = {.step = steps[j], .phase = start * frame_unit}, b = a;
            struct sound_pair single[count], both[count];
            sound_mix_span(&mono, &a, &one, NULL, single, count);
            sound_mix_span(&stereo, &b, &two, NULL, both, count);
            for (unsigned i = 0; i < count; ++i) {
                double wanted = steps[j] == frame_unit ? data[start + i] : both[i].left;
                if (single[i].left != wanted || single[i].right != wanted || both[i].left != wanted ||
                    (steps[j] == frame_unit && both[i].right != pairs[start + i][1]))
                    return 0;
            }
        }
    }
    return 1;
}

static void test_loops(void)
{
    struct sound_format stereo = {{WAVE_FORMAT_PCM, 2, 48000, 192000, 4, 16, 0}, 0};
    int16_t turns[][2] = {{32767, -32768}, {-32768, 32767}, {0, 0}};
    tell("one-frame loops and steps longer than the loop, with opposite extremes on the two sides",
         same_loop(stereo, (const BYTE *)turns, sizeof(turns[0])) && same_loop(stereo, (const BYTE *)turns, sizeof(turns)));
    struct sound_format packed = {{WAVE_FORMAT_XBOX_ADPCM, 1, 22050, 0, 36, 4, 2}, sound_packed_frames};
    BYTE data[3 * adpcm_bytes_per_channel - 7];
    for (unsigned i = 0; i < sizeof(data); ++i)
        data[i] = (BYTE)next();
    tell("a loop ending in a partial packed block, across a source refill", same_loop(packed, data, sizeof(data)));
}

/* Give two streams the same samples. One packet lets the resampler
   read ahead. Packets shorter than an oscillator step force separate
   reads. Start the attack partway through a step so the end of its
   rise also cuts a step in two. */
static int same_steps(LPDIRECTSOUND device)
{
    WAVEFORMATEX wave = {WAVE_FORMAT_PCM, 1, 32000, 64000, 2, 16, 0};
    DSSTREAMDESC desc = {.dwMaxAttachedPackets = 64, .lpwfxFormat = &wave};
    LPDIRECTSOUNDSTREAM s[2];
    static int16_t data[1024];
    static struct sound_mix mix[2];
    test_fill_level_samples(data, 1024);
    for (unsigned i = 0; i < 2; ++i) {
        if (IDirectSound_CreateSoundStream(device, &desc, &s[i], NULL) != S_OK)
            return 0;
        IDirectSoundStream_SetFilter(s[i], &(DSFILTERDESC){DSFILTER_MODE_DLS2, 0, {0xef00, 0x6500}});
        IDirectSoundStream_SetLFO(s[i], &(DSLFODESC){.dwDelta = 401, .lAmplitudeModulation = 25, .lFilterCutOffRange = 8});
        unsigned length = i ? 16 : 1024;
        for (unsigned at = 0; at < 1024; at += length) {
            XMEDIAPACKET packet = {data + at, length * sizeof(*data), NULL, NULL, NULL, NULL};
            if (test_stream_calls(s[i])->submit(s[i], &packet, NULL) != S_OK)
                return 0;
        }
        sound_stream_mix(s[i], &mix[i], 11);
        IDirectSoundStream_SetEG(s[i], &(DSENVELOPEDESC){.dwEG = DSEG_AMPLITUDE, .dwMode = DSEG_MODE_ATTACK,
                                                       .dwAttack = 1, .dwSustain = 213});
    }
    for (unsigned block = 0; block < 6; ++block) {
        memset(mix, 0, sizeof(mix));
        for (unsigned i = 0; i < 2; ++i)
            sound_stream_mix(s[i], &mix[i], 213);
        if (memcmp(mix[0].dry, mix[1].dry, sizeof(mix[0].dry)) || s[0]->age != s[1]->age ||
            memcmp(s[0]->filter.section, s[1]->filter.section, sizeof(s[0]->filter.section)))
            return 0;
    }
    return 1;
}

static int sums(void)
{
    test_sides();
    test_channels();
    test_loops();
    curve_error();
    tell("mono and stereo agree at the mix rate, at whole rows and between rows", same_mono());
    DSFILTERDESC stereo = {DSFILTER_MODE_DLS2, 0, {0xf000, 0x8000, 0xe800, 0x4000}};
    DSFILTERDESC both = {DSFILTER_MODE_MULTI, 2, {0xe000, 0x4000, 0xd000, 0x1000}};
    tell("stereo filter samples and delays", same_filter(stereo, 2));
    tell("both filter stages and their delays", same_filter(both, 1));
    LPDIRECTSOUND device;
    test_clock(0);
    if (DirectSoundCreate(NULL, &device, NULL) != S_OK)
        return 1;
    tell("reading ahead across changes of cutoff, level and envelope", same_steps(device));
    IDirectSound_Release(device);
    printf("DONE\n");
    return 0;
}

/* ---- the play ---- */

enum { streams = 3, packets = 2, play_ms = 3000, game_ms = 20, sound_frames = 48000 };
static LPDIRECTSOUND device;
static LPDIRECTSOUNDBUFFER voice, far_voice;
static LPDIRECTSOUNDSTREAM stream[streams];
static int16_t sound[streams][sound_frames];
static unsigned place[streams]; /* how much of each sound its stream has got */

/* Saves the first voice's X coordinate and each stream's volume from the
   latest game frame. set_the_same repeats these settings between frames. */
static struct {
    float x;
    LONG volume[streams];
} now;
/* sound_format_pitch rounded for a sound of 22,050 samples a second */
enum { pitch_of_22050 = -4597 };
/* no rise, and a fall of two release units, 20 ms, after a flush */
static const DSENVELOPEDESC falling = {.dwEG = DSEG_AMPLITUDE, .dwMode = DSEG_MODE_ATTACK, .dwRelease = 2, .dwSustain = 255};
static const DSI3DL2BUFFER blocked = {.lDirect = -300, .lDirectHF = -900, .lRoom = -500, .lRoomHF = -200};

static DWORD status_of(LPDIRECTSOUNDSTREAM s)
{
    DWORD status = 0;
    test_stream_calls(s)->status(s, &status);
    return status;
}

/* Gives each stream packets of uneven lengths, as many as it takes. */
static void feed(void)
{
    for (unsigned i = 0; i < streams; ++i)
        while ((status_of(stream[i]) & DSSTREAMSTATUS_READY) && place[i] < sound_frames) {
            unsigned frames = 300 + (place[i] * 7919u + i) % 1500;
            if (frames > sound_frames - place[i])
                frames = sound_frames - place[i];
            XMEDIAPACKET packet = {sound[i] + place[i], frames * sizeof(**sound), NULL, NULL, NULL, NULL};
            test_stream_calls(stream[i])->submit(stream[i], &packet, NULL);
            place[i] += frames;
        }
}

static int open_play(void)
{
    static WAVEFORMATEX wave = {WAVE_FORMAT_PCM, 1, 22050, 44100, 2, 16, 0};
    if (DirectSoundCreate(NULL, &device, NULL) != S_OK)
        return 0;
    DirectSoundUseLightHRTF4Channel();
    voice = test_create_placed_voice(NULL, FLT_MAX);
    far_voice = test_create_placed_voice(NULL, FLT_MAX);
    if (!voice || !far_voice || !test_load_reflection())
        return 0;
    voice->flags |= DSBCAPS_MIXIN;
    far_voice->flags |= DSBCAPS_MIXIN;
    IDirectSoundBuffer_SetFilter(far_voice, &wall);
    IDirectSoundBuffer_SetI3DL2Source(far_voice, &blocked, DS3D_IMMEDIATE);
    for (unsigned i = 0; i < streams; ++i) {
        DSSTREAMDESC desc = {.dwMaxAttachedPackets = packets, .lpwfxFormat = &wave};
        if (IDirectSound_CreateSoundStream(device, &desc, &stream[i], NULL) != S_OK)
            return 0;
        test_fill_level_samples(sound[i], sound_frames);
        IDirectSoundStream_SetOutputBuffer(stream[i], i ? far_voice : voice);
        IDirectSoundStream_SetFilter(stream[i], &open_filter);
        IDirectSoundStream_SetEG(stream[i], &falling);
    }
    return 1;
}

/* A frame of the game's: its work call, a refill if needed, new levels and pitches, now and then a flush that lets a
   stream fall silent, then new places and the commit. */
static void play_one_game_frame(unsigned number)
{
    DirectSoundDoWork();
    feed();
    for (unsigned i = 0; i < streams; ++i) {
        now.volume[i] = -(LONG)(number * 37 % 900) - 100 * (LONG)i;
        IDirectSoundStream_SetVolume(stream[i], now.volume[i]);
        IDirectSoundStream_SetPitch(stream[i], pitch_of_22050 + (LONG)(number * 53 % 600) + 900 * (LONG)i);
    }
    if (number % 16 == 9)
        IDirectSoundStream_FlushEx(stream[number / 16 % streams], 0, DSSTREAMFLUSHEX_ASYNC | DSSTREAMFLUSHEX_ENVELOPE);
    now.x = (float)(number % 40) - 20;
    IDirectSoundBuffer_SetPosition(voice, now.x, 0, 2, DS3D_DEFERRED);
    IDirectSoundBuffer_SetPosition(far_voice, 3 - (float)(number % 9), 1, -1, DS3D_DEFERRED);
    IDirectSound_CommitDeferredSettings(device);
}

/* The calls that change nothing for the mixer. Returns 1 if none of them mixed. */
static int set_the_same(void)
{
    DWORD before = test_mix_frame();
    for (unsigned i = 0; i < streams; ++i) {
        IDirectSoundStream_SetVolume(stream[i], now.volume[i]);
        IDirectSoundStream_SetFilter(stream[i], &open_filter);
        IDirectSoundStream_SetEG(stream[i], &falling);
        IDirectSoundStream_SetOutputBuffer(stream[i], i ? far_voice : voice);
        IDirectSoundStream_Pause(stream[i], DSSTREAMPAUSE_RESUME);
    }
    IDirectSoundBuffer_SetFilter(far_voice, &wall);
    IDirectSoundBuffer_SetPosition(voice, now.x + 1, 0, 2, DS3D_DEFERRED);
    IDirectSoundBuffer_SetPosition(voice, now.x, 0, 2, DS3D_DEFERRED);
    IDirectSoundBuffer_SetI3DL2Source(far_voice, &blocked, DS3D_DEFERRED);
    return test_mix_frame() == before;
}

/* Asks every stream for its status, then mixes and asks again. Adds to WRONG each answer that is not the same, and to
   UNMIXED_ROUNDS one if none of the first answers mixed. */
static void ask(unsigned *wrong, unsigned *unmixed_rounds)
{
    DWORD answer[streams], before = test_mix_frame();
    for (unsigned i = 0; i < streams; ++i)
        answer[i] = status_of(stream[i]);
    *unmixed_rounds += test_mix_frame() == before;
    sound_lock_and_mix();
    sound_unlock();
    for (unsigned i = 0; i < streams; ++i)
        *wrong += status_of(stream[i]) != answer[i];
}

static int play(const char *mode)
{
    unsigned wrong = 0, unmixed_rounds = 0, rounds_asked = 0, mixed = 0;
    test_clock(0);
    if (!open_play())
        return 1;
    IDirectSoundBuffer_Play(voice, 0, 0, 0);
    IDirectSoundBuffer_Play(far_voice, 0, 0, 0);
    for (unsigned ms = 0; ms < play_ms; ++ms) {
        if (ms % game_ms == 0)
            play_one_game_frame(ms / game_ms);
        if (!strcmp(mode, "asked")) {
            mixed += !set_the_same();
            if (ms % 7 == 0)
                ask(&wrong, &unmixed_rounds), ++rounds_asked;
        } else if (!strcmp(mode, "mixed")) {
            sound_lock_and_mix();
            sound_unlock();
        }
        test_advance(1);
    }
    DirectSoundDoWork();
    IDirectSound_Release(device);
    if (!strcmp(mode, "asked")) {
        tell("a call that sets what is set, or what counts from the next commit on, does not mix", !mixed);
        tell("a stream's status is the one it has once all that is due is mixed", !wrong);
        printf("ASKED %u WITHOUT %u\n", rounds_asked, unmixed_rounds);
        tell("and most answers come without mixing", unmixed_rounds > rounds_asked * 3 / 4 && unmixed_rounds < rounds_asked);
    }
    printf("DONE\n");
    return 0;
}

int main(int count, char **words)
{
    if (count == 2 && !strcmp(words[1], "sums"))
        return sums();
    return count == 3 && !strcmp(words[1], "play") ? play(words[2]) : 2;
}
