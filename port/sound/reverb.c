/* Renders the echo of the two rooms (docs/mixing.md, "Rooms"). Each room
   gives the front and rear speaker pairs their own early reflections and
   a late field that fades away. Start at sound_room_set for the settings.
   For playback, sound_room_mix calls room_block to spread the input over
   time, feed the delay lines and mix the early reflections with the late field. */
#include "state.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>

/* The lines' sizes in frames. Each is a power of two, so a line goes round by
   a mask. The first holds the two delays of up to a second each that the game
   can set, one after the other. */
enum { pre_size = 131072, line_size = 4096, diffuser_size = 512, lines = 8, diffusers = 4 };

/* Each row of speakers (front and rear) has a left and a right side. */
enum { sides = 2, behind = 1, rows = 2, outputs = rows * sides };

/* These four delays are in frames. When diffusion is on, four all-pass
   filters spread the input out in time after the room filters its highs.
   They leave its spectrum unchanged. At full diffusion they turn one click
   into dozens of returns within about 10 ms. None exceeds a quarter of
   the original click. Both the early reflections and the late field use
   this sound. At full diffusion, neither returns an isolated copy of the input.
   A lone copy of a footstep or a shot a few tens of milliseconds
   later sounds like a second footstep or shot. */
static const unsigned diffuser_delay[diffusers] = {31, 79, 151, 293};

/* Each output gets four early reflections of equal strength. The first
   front reflections start at the delay the game sets. The game counts
   the delay to the late field from there. The table gives each reflection's
   position as a fraction of that interval.
   Each reflection gets half the early gain, so their powers add up to
   the requested power when the reflections are unrelated. Reversing one
   sign gives the requested gain at zero frequency too. At other frequencies
   the delays affect how the reflections add up. */
enum { taps = 4 };
static const double tap_place[outputs][taps] = {
    {0, .23, .49, .83}, {0, .31, .59, .74}, {.07, .38, .66, .91}, {.13, .27, .53, .97}};
static const double tap_sign[taps] = {1, 1, -1, 1};

/* The late field: eight delay lines whose ends are mixed and fed back into
   all of them, so each return makes eight, and those sixty-four. An output
   takes four of the lines, one turned over, each at a place of its own along
   the line. These places spread the first returns over about the time
   the shortest line takes. The front left output takes the
   first four lines and the front right output the last four. The rear
   speakers swap these groups and tap the lines at different points.
   LINE_LENGTH is in frames. LINE_PLACE is a fraction of the line's length. */
static const unsigned line_length[lines] = {1429, 1723, 1877, 2137, 1493, 1747, 1933, 2203};
static const double line_place[rows][lines] = {
    {0, .26, .47, .61, .03, .22, .43, .65}, {.12, .35, .57, .07, .15, .31, .53, .05}};
static const double line_sign[lines] = {1, 1, -1, 1, 1, -1, 1, 1};
/* The mix that feeds each line. Fed in their own order, a way through two
   lines and the way back through them would be equally long and add up, and
   four of the lines would hold more than the others. This order reduces
   the difference between left and right. The difference depends on the room settings. */
static const unsigned line_mix[lines] = {2, 4, 7, 6, 1, 0, 3, 5};

struct line {
    float past[line_size];
    unsigned length, place[rows];
    struct sound_bands gain; /* a way through the line: by the decay time, and by the highs' own */
    struct sound_split band;
};

struct sound_reverb {
    uint32_t frame;
    /* Consecutive frames in which the room writes only zeros to its
       delay lines and all four outputs. */
    uint32_t quiet;
    unsigned late_delay, tap[outputs][taps];
    double level, rolloff, early, late, diffusion;
    double late_normalization; /* the gain that keeps the late field at its level, by the four lines an output takes */
    float pre[pre_size];    /* input after the all-pass filters, whose delay lines are in SCATTER */
    float scatter[diffusers][diffuser_size];
    struct line line[lines];
    struct sound_bands input; /* the loss of the input's highs */
    struct sound_split input_band;
};

static double bound(double value, double low, double high)
{
    return fmax(low, fmin(high, isfinite(value) ? value : low));
}

/* The game's volume as a gain. Unlike sound_level's it can be above 1. */
static double return_gain(LONG value, LONG maximum)
{
    return value <= sound_silent ? 0 : pow(10, fmin(maximum, value) / 2000);
}

/* Empties both rooms and gives their memory back. */
void sound_room_reset(struct sound_image *image)
{
    for (unsigned i = 0; i < sound_rooms; ++i) {
        free(image->rooms[i]);
        image->rooms[i] = NULL;
    }
}

/* Takes over what the game has set for EFFECT, when that is one of the two
   rooms. A room at silence is emptied. */
void sound_room_set(struct sound_image *image, DWORD effect)
{
    enum { first_room_effect = 9, second_room_effect = 8 };
    if (effect != first_room_effect && effect != second_room_effect)
        return;
    struct sound_reverb **slot = &image->rooms[first_room_effect - effect];
    const DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION *d = &image->settings[effect];
    const port_dsi3dl2reverb *p = &d->I3DL2Reverb;
    if (d->effectType != DSFX_EFFECT_TYPE_I3DL2REVERB || p->lRoom <= sound_silent) {
        free(*slot);
        *slot = NULL;
        return;
    }
    if (!*slot)
        *slot = calloc(1, sizeof(**slot));
    struct sound_reverb *r = *slot;
    if (!r)
        return;

    /* the room's level, the early reflections and when the late field starts */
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

    /* what the input goes through: the all-passes and the loss of its highs */
    double diffusion = .7 * bound(p->flDiffusion, 0, 100) / 100;
    if (!r->diffusion && diffusion)
        memset(r->scatter, 0, sizeof(r->scatter));
    r->diffusion = diffusion;
    double reference = p->flHFReference > 0 ? bound(p->flHFReference, 30, 20000) : 5000;
    sound_bands_set(&r->input, 1, sound_level(p->lRoomHF), reference);

    /* Higher density shortens the late field's delay lines. Each line loses
       the share of the sound that decays during one trip through it.
       The game's decay time is the time for the level to fall by 60 dB. */
    const double gain_after_60_db = .001;
    double spacing = 1 - .45 * bound(p->flDensity, 0, 100) / 100;
    double decay = bound(p->flDecayTime, .05, 30);
    double hf_decay = decay * bound(p->flDecayHFRatio, .1, 4);
    double sum_squared_gains = 0;
    for (unsigned k = 0; k < lines; ++k) {
        struct line *l = &r->line[k];
        l->length = (unsigned)lrint(line_length[k] * spacing);
        for (unsigned row = 0; row < rows; ++row)
            l->place[row] = (unsigned)lrint(l->length * line_place[row][k]);
        double seconds = (double)l->length / sound_output_rate;
        sound_bands_set(&l->gain, pow(gain_after_60_db, seconds / decay),
                        pow(gain_after_60_db, seconds / hf_decay), reference);
        /* Round the product before adding it, including on hosts with fused multiply-add. */
        double power = l->gain.low * l->gain.low;
        sum_squared_gains += power;
    }
    /* Set the late field's gain from an estimate of its low-frequency
       power. This keeps a longer decay from making the echo louder.
       Count the input power as 1 and assume the returning sounds are
       unrelated, so their powers add. Each line receives the input and
       one eighth of the power from all eight ends. Using the gains of
       the low bands gives
       POWER_PER_LINE = 1 + POWER_PER_LINE * SUM_SQUARED_GAINS / 8.
       Each output takes four lines. Reduce its gain to account for their
       combined power. */
    double power_per_line = 1 + sum_squared_gains / lines / (1 - sum_squared_gains / lines);
    r->late_normalization = 1 / sqrt(lines / 2 * power_per_line);
}

/* How fast a source fades in the room as it goes away. The room must be there. */
double sound_room_rolloff(unsigned room)
{
    return sound_device.image->rooms[room]->rolloff;
}

/* Returns the sample to store in a delay line and sets SOUNDING if it is nonzero.
   As in sound_settle, subnormal samples become zero because a fading tail can
   otherwise round back to the same tiny value and slow the processor down.
   With subnormals retained, two rooms in the timing test cost 28 times as
   much with no input as with sound. Even the largest subnormal float is
   about 38 orders of magnitude below one output step. */
static float line_value(double value, int *sounding)
{
    float stored = (float)value;
    if (fabsf(stored) < FLT_MIN)
        return 0;
    *sounding = 1;
    return stored;
}

/* Adds LINE from FROM on, times GAIN, to SUM. The line goes round, so this
   takes it in up to two pieces. */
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

/* Mixes the eight line ends in three rounds of sums and differences.
   Each result takes an equal share of every end, with some signs reversed.
   To preserve total power, the caller first scales each end by the
   square root of one eighth. */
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

/* The input, its two sides as one, goes through the loss of its highs and the
   all-passes into PRE, from which the reflections and the late field take it.
   Clears SOUNDING and sets it for each frame that wrote anything but zeros. */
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
    sound_settle(&band.low);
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

/* The late field: takes the ends of the lines, mixes them and writes them back
   to the lines' starts together with the input. The shortest line is longer
   than a block, so a whole block of ends is there before any is written. */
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
        sound_settle(&band.low);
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

/* The room's four outputs: the early reflections out of PRE and the late field
   out of the lines. */
static void mix_outputs(struct sound_reverb *r, struct sound_pair *wet, struct sound_pair *wet_behind,
                        int *sounding, unsigned frames)
{
    uint32_t start = r->frame;
    for (unsigned o = 0; o < outputs; ++o) {
        unsigned row = o / sides, side = o % sides, bank = row == behind ? !side : side;
        double out[sound_block_frames];
        memset(out, 0, frames * sizeof(*out));
        for (unsigned k = 0; k < taps; ++k)
            add_line(out, r->pre, pre_size, start - r->tap[o][k], r->level * r->early * tap_sign[k], frames);
        for (unsigned k = bank * lines / 2; k < (bank + 1) * lines / 2; ++k)
            add_line(out, r->line[k].past, line_size, start - r->line[k].place[row],
                     r->level * r->late * r->late_normalization * line_sign[k], frames);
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

/* Renders a block of the room's early reflections and late field for the front
   and rear pairs. QUIET counts consecutive silent frames up to the length of
   the longest line. */
static void room_block(struct sound_reverb *r, const struct sound_pair *in, struct sound_pair *wet,
                       struct sound_pair *wet_behind, unsigned frames)
{
    int sounding[sound_block_frames];
    diffuse_input(r, in, sounding, frames);
    step_feedback_lines(r, sounding, frames);
    mix_outputs(r, wet, wet_behind, sounding, frames);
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

/* Whether a block of the room can be left out: the room has written only zeros
   for as long as its longest line, its filters hold nothing and nothing comes
   in. It would give zeros and leave its lines as they are. */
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
    for (unsigned room = 0; room < sound_rooms; ++room) {
        struct sound_reverb *r = sound_device.image->rooms[room];
        if (!r)
            continue;
        struct sound_pair wet[sound_block_frames], wet_behind[sound_block_frames];
        if (room_still(r, mix->send[room], frames)) {
            r->frame += frames;
            memset(wet, 0, frames * sizeof(*wet));
            memset(wet_behind, 0, frames * sizeof(*wet_behind));
        } else {
            room_block(r, mix->send[room], wet, wet_behind, frames);
        }
        sound_room_return(mix, room, wet, wet_behind, frames);
    }
}
