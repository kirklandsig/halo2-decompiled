/* Two Schroeder rooms with early reflections and frequency-dependent decay,
   each with an echo for the two speakers in front and one for the two behind. */
#include "state.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>

enum { pre_size = 131072, comb_size = 4096, diffuser_size = 512, combs = 4, diffusers = 2 };

/* The echo's four ways out: an ear in front, or one behind. */
enum { ears = 2, ahead = 0, behind = 1, sides = 2 };

/* How much later the echo behind begins, in frames: its first reflection
   and the first pass of its late field, 8 and 12 ms, as from a wall further
   off. Both are one plain repeat of the sound, so they are apart from the
   same repeat in front only by their time. */
enum { behind_early = 389, behind_late = 571 };

/* What each of the four outputs takes of the eight combs. An ear in front
   takes its own four, one of them turned over: the combs all swing together
   at the lowest tones, where four that add up would be twice as loud as four
   that come apart, and with one turned over they are nearly as loud as at any
   other tone. An ear behind takes some of its own side's combs and some of
   the other side's. Its weights cancel at the lowest tones, and no two of the
   four outputs have anything in common: the products of their weights add
   up to nothing. Each output's squares add up to four. */
#define THIRD 0.57735026918962576 /* the root of a third */
static const double take_ahead[combs] = {1, 1, 1, -1};
static const double take_behind[ears][combs] = {{1, -1, 0, 0}, {THIRD, THIRD, -2 * THIRD, 0}}; /* own side, other */

struct comb {
    float line[comb_size];
    unsigned length;
    double low_gain, high_gain;
    struct sound_split band;
};

struct sound_reverb {
    uint32_t frame;
    /* Frames in a row in which the room took no input and wrote nothing
       but zeros (to every line and both outputs). */
    uint32_t quiet;
    unsigned early_delay, late_delay;
    double level, high, rolloff, early, late, diffusion, crossover;
    double even[sides][ears]; /* the gain that keeps a late field at its level */
    float pre[pre_size];
    struct comb comb[ears][combs];
    float scatter[sides][ears][diffusers][diffuser_size];
    struct sound_split output_band[sides][ears];
};

/* The band split's step, as sound_low_band takes it, kept here so the
   rooms make no call for it: on the 32-bit host a call returns its double
   through the x87 unit's stack even when the arithmetic is SSE2's, and
   those calls were about two fifths of the rooms' time (2026-12-16). */
static double low_band(struct sound_split *s, double input, double coefficient)
{
    s->low = coefficient * (input + s->previous) + (1 - 2 * coefficient) * s->low;
    s->previous = input;
    return s->low;
}

static double bound(double value, double low, double high)
{
    return fmax(low, fmin(high, isfinite(value) ? value : low));
}

static double return_gain(LONG value, LONG maximum)
{
    return value <= -6400 ? 0 : pow(10, fmin(maximum, value) / 2000);
}

void sound_room_reset(struct sound_image *image)
{
    for (unsigned i = 0; i < sound_rooms; ++i) {
        free(image->rooms[i]);
        image->rooms[i] = NULL;
    }
}

void sound_room_set(struct sound_image *image, DWORD effect)
{
    /* The game updates its first and second listener environments at 9 and 8. */
    if (effect != 9 && effect != 8)
        return;
    struct sound_reverb **slot = &image->rooms[9 - effect];
    const DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION *d = &image->settings[effect];
    const port_dsi3dl2reverb *p = &d->I3DL2Reverb;
    if (d->effectType != DSFX_EFFECT_TYPE_I3DL2REVERB || p->lRoom <= -6400) {
        free(*slot);
        *slot = NULL;
        return;
    }
    if (!*slot)
        *slot = calloc(1, sizeof(**slot));
    struct sound_reverb *r = *slot;
    if (!r)
        return;
    r->level = sound_level(p->lRoom);
    r->high = sound_level(p->lRoomHF);
    r->rolloff = fmin(fmax(0, p->flRoomRolloffFactor), FLT_MAX);
    r->early = return_gain(p->lReflections, 1000);
    r->late = return_gain(p->lReverb, 2000);
    r->early_delay = (unsigned)lrint(sound_output_rate * bound(p->flReflectionsDelay, 0, 1));
    r->late_delay = r->early_delay + (unsigned)lrint(sound_output_rate * bound(p->flReverbDelay, 0, 1));
    double diffusion = .7 * bound(p->flDiffusion, 0, 100) / 100;
    if (!r->diffusion && diffusion)
        memset(r->scatter, 0, sizeof(r->scatter));
    r->diffusion = diffusion;
    double reference = p->flHFReference > 0 ? bound(p->flHFReference, 30, 20000) : 5000;
    r->crossover = sound_crossover(reference);

    static const unsigned lengths[ears][combs] = {{1429, 1723, 1877, 2137}, {1493, 1747, 1933, 2203}};
    double spacing = 1 - .45 * bound(p->flDensity, 0, 100) / 100;
    double decay = bound(p->flDecayTime, .05, 30);
    double hf_decay = decay * bound(p->flDecayHFRatio, .1, 4);
    double kept[ears][combs];
    for (unsigned ch = 0; ch < ears; ++ch)
        for (unsigned i = 0; i < combs; ++i) {
            struct comb *c = &r->comb[ch][i];
            c->length = (unsigned)lrint(lengths[ch][i] * spacing);
            double seconds = (double)c->length / sound_output_rate;
            c->low_gain = pow(.001, seconds / decay);
            c->high_gain = pow(.001, seconds / hf_decay);
            kept[ch][i] = c->low_gain * c->low_gain;
        }
    /* The late level names the whole loudness of the late field, whatever the
       decay time. Each output has the input once, as the first pass, and an
       average of what combs give back after it: G * G / (1 - G * G) of the
       input's power from a comb with a gain of G. */
    for (unsigned ear = 0; ear < ears; ++ear) {
        double power_ahead = 1, power_behind = 1;
        for (unsigned ch = 0; ch < ears; ++ch)
            for (unsigned i = 0; i < combs; ++i) {
                double back = kept[ch][i] / (1 - kept[ch][i]) / (combs * combs);
                double weight = take_behind[ch != ear][i];
                power_ahead += ch == ear ? back : 0;
                power_behind += weight * weight * back;
            }
        r->even[ahead][ear] = 1 / sqrt(power_ahead);
        r->even[behind][ear] = 1 / sqrt(power_behind);
    }
}

double sound_room_rolloff(unsigned group)
{
    return sound_device.image->rooms[group]->rolloff;
}

/* The lines keep a value that would be subnormal as zero. A tail left to
   decay goes on into the subnormal range and stays there (each step rounds
   back to the same tiny value), and the host's floating-point unit takes
   many times as long over every subnormal operand: two rooms with no input
   cost 28 times as much as with sound going in (2026-12-16). A subnormal
   float is 40 orders of magnitude below the output's last bit. */
static float line_value(double value, int *sounding)
{
    float stored = (float)value;
    if (fabsf(stored) < FLT_MIN)
        return 0;
    *sounding = 1;
    return stored;
}

static void add_weighted(double *sum, const double *value, double weight, unsigned frames)
{
    if (weight != 0)
        for (unsigned i = 0; i < frames; ++i)
            sum[i] += weight * value[i];
}

/* An ear's late field X through its two all-passes and, with the early
   reflection added, the output band. EVEN is the late field's own gain. */
static void room_out(struct sound_reverb *r, unsigned side, unsigned ear, double *x, const double *early,
                     double even, uint32_t start, unsigned frames, int *sounding, double *out)
{
    static const unsigned delays[sides][ears][diffusers] = {{{211, 73}, {223, 83}}, {{241, 97}, {257, 107}}};
    double cross = r->crossover;
    if (r->diffusion) {
        double diffusion = r->diffusion;
        for (unsigned k = 0; k < diffusers; ++k) {
            float *line = r->scatter[side][ear][k];
            unsigned delay = delays[side][ear][k];
            for (unsigned i = 0; i < frames; ++i) {
                double past = line[(start + i - delay) & (diffuser_size - 1)];
                double y = past - diffusion * x[i];
                line[(start + i) & (diffuser_size - 1)] = line_value(x[i] + diffusion * y, &sounding[i]);
                x[i] = y;
            }
        }
    }
    struct sound_split band = r->output_band[side][ear];
    double late_gain = r->late * even, level = r->level, high = r->high;
    for (unsigned i = 0; i < frames; ++i) {
        double v = early[i] + late_gain * x[i];
        double low = low_band(&band, v, cross);
        out[i] = level * (high * v + (1 - high) * low);
        if (out[i] != 0)
            sounding[i] = 1;
    }
    r->output_band[side][ear] = band;
}

/* One block of a room (at most sound_block_frames), each line taken
   through the whole block in turn: the input line first (its delays are
   at least 0 and at most two seconds and a little, so every read finds what
   a frame-by-frame pass would), then each comb (the shortest, 786 frames,
   is longer than a block, so no comb reads what the same block writes),
   each all-pass (shorter: its frames in order) and the output band. Each
   value is worked out with the same operations in the same order as one
   frame at a time, so the result is the same to the bit; keeping the
   band states and gains in registers through a block takes 31% less time
   than a frame at a time at -O1, 14% at -O3.

   The echo behind is not the one in front: the game gives the speakers
   behind the same level as those in front, and one echo from both adds up
   to 4.6 dB more on two speakers, where two echoes of the same loudness add
   1.8. Combs of its own would cost as much again as the ones in front, so
   it takes the same eight another way (take_behind). The combs' first pass
   is the input itself, at once from all of them: what the weights leave of
   it is made up from the input line, in front to the whole of it, behind
   (where nothing is left) with the whole of it a little later. */
static void room_block(struct sound_reverb *r, const struct sound_pair *in, struct sound_pair *wet,
                       struct sound_pair *wet_behind, unsigned frames)
{
    uint32_t start = r->frame;
    double cross = r->crossover;
    int sounding[sound_block_frames];
    double early[sides][sound_block_frames], late[sides][sound_block_frames], out[sound_block_frames];
    double x[sides][ears][sound_block_frames], value[sound_block_frames];
    for (unsigned i = 0; i < frames; ++i) {
        sounding[i] = 0;
        r->pre[(start + i) & (pre_size - 1)] = line_value((in[i].left + in[i].right) / 2, &sounding[i]);
    }
    for (unsigned side = 0; side < sides; ++side) {
        uint32_t early_at = start - r->early_delay - (side == behind ? behind_early : 0);
        uint32_t late_at = start - r->late_delay - (side == behind ? behind_late : 0);
        for (unsigned i = 0; i < frames; ++i) {
            early[side][i] = r->early * r->pre[(early_at + i) & (pre_size - 1)];
            late[side][i] = r->pre[(late_at + i) & (pre_size - 1)];
        }
    }
    for (unsigned ch = 0; ch < ears; ++ch)
        for (unsigned i = 0; i < frames; ++i) {
            x[ahead][ch][i] = combs / 2 * late[ahead][i];
            x[behind][ch][i] = combs * late[behind][i];
        }
    for (unsigned ch = 0; ch < ears; ++ch)
        for (unsigned k = 0; k < combs; ++k) {
            struct comb *c = &r->comb[ch][k];
            struct sound_split band = c->band;
            double high_gain = c->high_gain, low_part = c->low_gain - c->high_gain;
            uint32_t from = start - c->length;
            for (unsigned i = 0; i < frames; ++i) {
                double past = c->line[(from + i) & (comb_size - 1)];
                double low = low_band(&band, past, cross);
                value[i] = late[ahead][i] + past * high_gain + low * low_part;
                c->line[(start + i) & (comb_size - 1)] = line_value(value[i], &sounding[i]);
            }
            c->band = band;
            add_weighted(x[ahead][ch], value, take_ahead[k], frames);
            for (unsigned ear = 0; ear < ears; ++ear)
                add_weighted(x[behind][ear], value, take_behind[ch != ear][k], frames);
        }
    for (unsigned side = 0; side < sides; ++side)
        for (unsigned ear = 0; ear < ears; ++ear) {
            struct sound_pair *to = side == behind ? wet_behind : wet;
            for (unsigned i = 0; i < frames; ++i)
                x[side][ear][i] /= combs;
            room_out(r, side, ear, x[side][ear], early[side], r->even[side][ear], start, frames,
                     sounding, out);
            for (unsigned i = 0; i < frames; ++i)
                if (ear)
                    to[i].right = out[i];
                else
                    to[i].left = out[i];
        }
    for (unsigned i = 0; i < frames; ++i)
        if (sounding[i])
            r->quiet = 0;
        else if (r->quiet < pre_size)
            ++r->quiet;
    r->frame = start + frames;
}

static int split_still(const struct sound_split *s)
{
    return s->low == 0 && s->previous == 0;
}

/* A room that has written only zeros for as long as its longest line, whose
   band states are exactly zero and which takes no input in this block
   would give exactly zero and leave every line as it is (zeros), so the
   block is skipped: only its frame count moves on. */
static int room_still(const struct sound_reverb *r, const struct sound_pair *in, unsigned frames)
{
    if (r->quiet < pre_size)
        return 0;
    for (unsigned ch = 0; ch < ears; ++ch) {
        if (!split_still(&r->output_band[ahead][ch]) || !split_still(&r->output_band[behind][ch]))
            return 0;
        for (unsigned i = 0; i < combs; ++i)
            if (!split_still(&r->comb[ch][i].band))
                return 0;
    }
    for (unsigned i = 0; i < frames; ++i) {
        int sounding = 0;
        line_value((in[i].left + in[i].right) / 2, &sounding);
        if (sounding)
            return 0;
    }
    return 1;
}

void sound_room_mix(struct sound_mix *mix, unsigned frames)
{
    if (!sound_device.image)
        return;
    for (unsigned group = 0; group < sound_rooms; ++group) {
        struct sound_reverb *r = sound_device.image->rooms[group];
        if (!r)
            continue;
        struct sound_pair wet[sound_block_frames], wet_behind[sound_block_frames];
        if (room_still(r, mix->send[group], frames)) {
            r->frame += frames;
            memset(wet, 0, frames * sizeof(*wet));
            memset(wet_behind, 0, frames * sizeof(*wet_behind));
        } else {
            room_block(r, mix->send[group], wet, wet_behind, frames);
        }
        sound_room_return(mix, group, wet, wet_behind, frames);
    }
}
