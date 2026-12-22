/* Two stereo Schroeder rooms with early reflections and frequency-dependent decay. */
#include "state.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>

enum { pre_size = 131072, comb_size = 4096, diffuser_size = 512, combs = 4, diffusers = 2 };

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
    float pre[pre_size];
    struct comb comb[2][combs];
    float scatter[2][diffusers][diffuser_size];
    struct sound_split output_band[2];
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

    static const unsigned lengths[2][combs] = {{1429, 1723, 1877, 2137}, {1493, 1747, 1933, 2203}};
    double spacing = 1 - .45 * bound(p->flDensity, 0, 100) / 100;
    double decay = bound(p->flDecayTime, .05, 30);
    double hf_decay = decay * bound(p->flDecayHFRatio, .1, 4);
    for (unsigned ch = 0; ch < 2; ++ch)
        for (unsigned i = 0; i < combs; ++i) {
            struct comb *c = &r->comb[ch][i];
            c->length = (unsigned)lrint(lengths[ch][i] * spacing);
            double seconds = (double)c->length / sound_output_rate;
            c->low_gain = pow(.001, seconds / decay);
            c->high_gain = pow(.001, seconds / hf_decay);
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

/* One block of a room (at most sound_block_frames), each line taken
   through the whole block in turn: the input line first (its delays are
   at least 0 and at most two seconds, so every read finds what a
   frame-by-frame pass would), then each comb (the shortest, 786 frames,
   is longer than a block, so no comb reads what the same block writes),
   each all-pass (shorter: its frames in order) and the output band. Each
   value is worked out with the same operations in the same order as one
   frame at a time, so the result is the same to the bit; keeping the
   band states and gains in registers through a block takes 31% less time
   than a frame at a time at -O1, 14% at -O3 (2026-12-16). */
static void room_block(struct sound_reverb *r, const struct sound_pair *in, struct sound_pair *wet, unsigned frames)
{
    uint32_t start = r->frame;
    double cross = r->crossover;
    int sounding[sound_block_frames];
    double early[sound_block_frames], late[sound_block_frames], x[sound_block_frames];
    for (unsigned i = 0; i < frames; ++i) {
        sounding[i] = 0;
        r->pre[(start + i) & (pre_size - 1)] = line_value((in[i].left + in[i].right) / 2, &sounding[i]);
    }
    for (unsigned i = 0; i < frames; ++i) {
        early[i] = r->early * r->pre[(start + i - r->early_delay) & (pre_size - 1)];
        late[i] = r->pre[(start + i - r->late_delay) & (pre_size - 1)];
    }
    for (unsigned ch = 0; ch < 2; ++ch) {
        for (unsigned i = 0; i < frames; ++i)
            x[i] = 0;
        for (unsigned k = 0; k < combs; ++k) {
            struct comb *c = &r->comb[ch][k];
            struct sound_split band = c->band;
            double high_gain = c->high_gain, low_part = c->low_gain - c->high_gain;
            uint32_t back = start - c->length;
            for (unsigned i = 0; i < frames; ++i) {
                double past = c->line[(back + i) & (comb_size - 1)];
                double low = low_band(&band, past, cross);
                double value = late[i] + past * high_gain + low * low_part;
                c->line[(start + i) & (comb_size - 1)] = line_value(value, &sounding[i]);
                x[i] += value;
            }
            c->band = band;
        }
        for (unsigned i = 0; i < frames; ++i)
            x[i] /= combs;
        if (r->diffusion) {
            static const unsigned delays[2][diffusers] = {{211, 73}, {223, 83}};
            double diffusion = r->diffusion;
            for (unsigned k = 0; k < diffusers; ++k) {
                float *line = r->scatter[ch][k];
                for (unsigned i = 0; i < frames; ++i) {
                    double past = line[(start + i - delays[ch][k]) & (diffuser_size - 1)];
                    double y = past - diffusion * x[i];
                    line[(start + i) & (diffuser_size - 1)] = line_value(x[i] + diffusion * y, &sounding[i]);
                    x[i] = y;
                }
            }
        }
        struct sound_split band = r->output_band[ch];
        double late_gain = r->late, level = r->level, high = r->high;
        for (unsigned i = 0; i < frames; ++i) {
            double v = early[i] + late_gain * x[i];
            double low = low_band(&band, v, cross);
            double out = level * (high * v + (1 - high) * low);
            if (ch)
                wet[i].right = out;
            else
                wet[i].left = out;
        }
        r->output_band[ch] = band;
    }
    for (unsigned i = 0; i < frames; ++i)
        if (sounding[i] || wet[i].left != 0 || wet[i].right != 0)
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
    for (unsigned ch = 0; ch < 2; ++ch) {
        if (!split_still(&r->output_band[ch]))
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
        struct sound_pair wet[sound_block_frames];
        if (room_still(r, mix->send[group], frames)) {
            r->frame += frames;
            memset(wet, 0, frames * sizeof(*wet));
            sound_room_return(mix, group, wet, frames);
            continue;
        }
        room_block(r, mix->send[group], wet, frames);
        sound_room_return(mix, group, wet, frames);
    }
}
