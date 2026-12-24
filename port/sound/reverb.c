/* Two rooms, each a group of early reflections and a late field that decays,
   with an echo for the two speakers in front and one for the two behind. */
#include "state.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>

enum { pre_size = 131072, line_size = 4096, diffuser_size = 512, lines = 8, diffusers = 4 };

/* Each row of speakers (front and rear) has a left and a right side. */
enum { sides = 2, behind = 1, rows = 2, outputs = rows * sides };

/* No part of a room may give the sound back as it went in: a lone copy of
   a footstep or a shot some tens of milliseconds after it is heard as a
   second one, and not as a room. So the input goes through four all-passes
   first. They leave its spectrum as it is and make one click a train of
   some dozens of returns within about 10 ms, none of them more than a
   quarter of it. Everything the room gives back is made of that. */
static const unsigned diffuser_delay[diffusers] = {31, 79, 151, 293};

/* The early reflections are a group: the first at the delay the game sets
   for them, the others up to the late field's start, whose delay the game
   counts from the first. Each output has four of its own (in parts of that
   time), equally loud, which have the early level together; with one of the
   four turned over they add up at the lowest tones to what they are at the
   others. */
enum { taps = 4 };
static const double tap_place[outputs][taps] = {
    {0, .23, .49, .83}, {0, .31, .59, .74}, {.07, .38, .66, .91}, {.13, .27, .53, .97}};
static const double tap_sign[taps] = {1, 1, -1, 1};

/* The late field: eight delay lines whose ends are mixed and fed back into
   all of them, so each return makes eight, and those sixty-four. An output
   takes four of the lines, one turned over, each at a place of its own along
   the line. These places cover the time the shortest line takes, so the
   field is as dense at its start as later. The two in front take the lines
   apart, and those behind take the other side's, elsewhere along them. */
static const unsigned line_length[lines] = {1429, 1723, 1877, 2137, 1493, 1747, 1933, 2203};
static const double line_place[rows][lines] = {
    {0, .26, .47, .61, .03, .22, .43, .65}, {.12, .35, .57, .07, .15, .31, .53, .05}};
static const double line_sign[lines] = {1, 1, -1, 1, 1, -1, 1, 1};
/* The mix that feeds each line. Fed in their own order, a way through two
   lines and the way back through them would be equally long and add up, and
   four of the lines would hold more than the others: left would be louder
   than right by a decibel. In this order they are within 0.15 dB. */
static const unsigned line_mix[lines] = {2, 4, 7, 6, 1, 0, 3, 5};

struct line {
    float past[line_size];
    unsigned length, place[rows];
    struct sound_bands gain; /* a way through the line: by the decay time, and by the highs' own */
    struct sound_split band;
};

struct sound_reverb {
    uint32_t frame;
    /* Frames in a row in which the room took no input and wrote nothing
       but zeros (to every line and both outputs). */
    uint32_t quiet;
    unsigned late_delay, tap[outputs][taps];
    double level, rolloff, early, late, diffusion;
    double even; /* the gain that keeps the late field at its level, by the four lines an output takes */
    float pre[pre_size];
    float scatter[diffusers][diffuser_size];
    struct line line[lines];
    struct sound_bands input;
    struct sound_split input_band;
};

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
    r->rolloff = fmin(fmax(0, p->flRoomRolloffFactor), FLT_MAX);
    r->early = return_gain(p->lReflections, 1000) / sqrt(taps);
    r->late = return_gain(p->lReverb, 2000);
    unsigned early_delay = (unsigned)lrint(sound_output_rate * bound(p->flReflectionsDelay, 0, 1));
    double span = sound_output_rate * bound(p->flReverbDelay, 0, 1);
    r->late_delay = early_delay + (unsigned)lrint(span);
    for (unsigned o = 0; o < outputs; ++o)
        for (unsigned k = 0; k < taps; ++k)
            r->tap[o][k] = early_delay + (unsigned)lrint(span * tap_place[o][k]);
    double diffusion = .7 * bound(p->flDiffusion, 0, 100) / 100;
    if (!r->diffusion && diffusion)
        memset(r->scatter, 0, sizeof(r->scatter));
    r->diffusion = diffusion;
    double reference = p->flHFReference > 0 ? bound(p->flHFReference, 30, 20000) : 5000;
    sound_bands_set(&r->input, 1, sound_level(p->lRoomHF), reference);

    double spacing = 1 - .45 * bound(p->flDensity, 0, 100) / 100;
    double decay = bound(p->flDecayTime, .05, 30);
    double hf_decay = decay * bound(p->flDecayHFRatio, .1, 4);
    double kept[lines], all = 0;
    for (unsigned k = 0; k < lines; ++k) {
        struct line *l = &r->line[k];
        l->length = (unsigned)lrint(line_length[k] * spacing);
        for (unsigned row = 0; row < rows; ++row)
            l->place[row] = (unsigned)lrint(l->length * line_place[row][k]);
        double seconds = (double)l->length / sound_output_rate;
        sound_bands_set(&l->gain, pow(.001, seconds / decay), pow(.001, seconds / hf_decay), reference);
        kept[k] = l->gain.low * l->gain.low;
        all += kept[k];
    }
    /* The late level names the whole loudness of the late field, whatever the
       decay time. Every line has the input once, and an eighth of the power
       at every line's end: 1 + E / 8 times the input's power, where the ends
       together have E, the sum of KEPT times that. */
    double through = 1 + all / lines / (1 - all / lines);
    r->even = 1 / sqrt(lines / 2 * through);
}

double sound_room_rolloff(unsigned group)
{
    return sound_device.image->rooms[group]->rolloff;
}

/* The lines keep a value that would be subnormal as zero. A tail left to
   decay goes on into the subnormal range and stays there (each step rounds
   back to the same tiny value), and the host's floating-point unit takes
   many times as long over every subnormal operand: two rooms with no input
   cost 28 times as much as with sound going in. A subnormal
   float is 40 orders of magnitude below the output's last bit. */
static float line_value(double value, int *sounding)
{
    float stored = (float)value;
    if (fabsf(stored) < FLT_MIN)
        return 0;
    *sounding = 1;
    return stored;
}

/* LINE from FROM on, times GAIN, added to SUM. The line wraps; each piece of
   it is taken in one run. */
static void add_line(double *restrict sum, const float *line, unsigned size, uint32_t from, double gain,
                     unsigned frames)
{
    if (gain == 0)
        return;
    for (unsigned i = 0; i < frames;) {
        unsigned at = (from + i) & (size - 1), run = size - at < frames - i ? size - at : frames - i;
        const float *restrict past = line + at;
        double *restrict to = sum + i;
        for (unsigned j = 0; j < run; ++j)
            to[j] += gain * past[j];
        i += run;
    }
}

/* The lines' ends, mixed: sums and differences in three rounds, so each of
   the eight results takes the same part of every end, some turned over, and
   the power stays what it was (the eighth's root is in the caller's gain). */
static void mix_ends(double end[lines][sound_block_frames], unsigned frames)
{
    for (unsigned half = lines / 2; half; half /= 2)
        for (unsigned k = 0; k < lines; ++k) {
            if (k & half)
                continue;
            double *restrict a = end[k], *restrict b = end[k + half];
            for (unsigned i = 0; i < frames; ++i) {
                double sum = a[i] + b[i], difference = a[i] - b[i];
                a[i] = sum;
                b[i] = difference;
            }
        }
}

static void diffuse_input(struct sound_reverb *r, const struct sound_pair *in, int *sounding, unsigned frames)
{
    uint32_t start = r->frame;
    double high = r->input.high, rest = r->input.low - high, step = r->input.step;
    double x[sound_block_frames];
    struct sound_split band = r->input_band;
    for (unsigned i = 0; i < frames; ++i) {
        double v = (in[i].left + in[i].right) / 2;
        x[i] = high * v + rest * sound_low_band(&band, v, step);
        sounding[i] = 0;
    }
    r->input_band = band;
    if (r->diffusion) {
        double diffusion = r->diffusion;
        for (unsigned k = 0; k < diffusers; ++k) {
            float *line = r->scatter[k];
            unsigned delay = diffuser_delay[k];
            for (unsigned i = 0; i < frames; ++i) {
                double past = line[(start + i - delay) & (diffuser_size - 1)];
                double y = past - diffusion * x[i];
                line[(start + i) & (diffuser_size - 1)] = line_value(x[i] + diffusion * y, &sounding[i]);
                x[i] = y;
            }
        }
    }
    for (unsigned i = 0; i < frames; ++i)
        r->pre[(start + i) & (pre_size - 1)] = line_value(x[i], &sounding[i]);
}

/* The shortest delay exceeds a block. Read all eight ends before writing
   the mix back so no line feeds itself within the block. */
static void step_feedback_lines(struct sound_reverb *r, int *sounding, unsigned frames)
{
    static const double part = 0.35355339059327379; /* the root of an eighth */
    uint32_t start = r->frame;
    double x[sound_block_frames], end[lines][sound_block_frames];
    for (unsigned k = 0; k < lines; ++k) {
        struct line *l = &r->line[k];
        double high = part * l->gain.high, rest = part * l->gain.low - high, step = l->gain.step;
        uint32_t from = start - l->length;
        struct sound_split band = l->band;
        for (unsigned i = 0; i < frames; ++i) {
            double past = l->past[(from + i) & (line_size - 1)];
            end[k][i] = past * high + sound_low_band(&band, past, step) * rest;
        }
        l->band = band;
    }
    mix_ends(end, frames);
    memset(x, 0, frames * sizeof(*x));
    add_line(x, r->pre, pre_size, start - r->late_delay, 1, frames);
    for (unsigned k = 0; k < lines; ++k) {
        float *past = r->line[k].past;
        const double *back = end[line_mix[k]];
        for (unsigned i = 0; i < frames; ++i)
            past[(start + i) & (line_size - 1)] = line_value(x[i] + back[i], &sounding[i]);
    }
}

static void mix_reflections(struct sound_reverb *r, struct sound_pair *wet, struct sound_pair *wet_behind,
                            int *sounding, unsigned frames)
{
    uint32_t start = r->frame;
    for (unsigned o = 0; o < outputs; ++o) {
        unsigned row = o / sides, side = o % sides, group = row == behind ? !side : side;
        double out[sound_block_frames];
        memset(out, 0, frames * sizeof(*out));
        for (unsigned k = 0; k < taps; ++k)
            add_line(out, r->pre, pre_size, start - r->tap[o][k], r->level * r->early * tap_sign[k], frames);
        for (unsigned k = group * lines / 2; k < (group + 1) * lines / 2; ++k)
            add_line(out, r->line[k].past, line_size, start - r->line[k].place[row],
                     r->level * r->late * r->even * line_sign[k], frames);
        struct sound_pair *to = row == behind ? wet_behind : wet;
        for (unsigned i = 0; i < frames; ++i) {
            if (out[i] != 0)
                sounding[i] = 1;
            if (side)
                to[i].right = out[i];
            else
                to[i].left = out[i];
        }
    }
}

/* Any nonzero input, feedback or output breaks the run of quiet frames. */
static void room_block(struct sound_reverb *r, const struct sound_pair *in, struct sound_pair *wet,
                       struct sound_pair *wet_behind, unsigned frames)
{
    int sounding[sound_block_frames];
    diffuse_input(r, in, sounding, frames);
    step_feedback_lines(r, sounding, frames);
    mix_reflections(r, wet, wet_behind, sounding, frames);
    for (unsigned i = 0; i < frames; ++i)
        if (sounding[i])
            r->quiet = 0;
        else if (r->quiet < pre_size)
            ++r->quiet;
    r->frame += frames;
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
    if (!split_still(&r->input_band))
        return 0;
    for (unsigned k = 0; k < lines; ++k)
        if (!split_still(&r->line[k].band))
            return 0;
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
