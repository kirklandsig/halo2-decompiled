/* Renders the echo of the two rooms (docs/mixing.md, "Rooms"). Each room
   gives the front and rear speaker pairs the same early reflections
   and different mixes of the late echo. Start at sound_room_set for the settings.
   For playback, sound_room_mix calls room_block to spread the input over
   time, feed the delay lines and mix the early reflections with the late field. */
#include "state.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>

/* Delay line capacities in frames. Powers of two let us wrap each
   index with a mask. PRE holds both delays the game can set, up to
   one second each. */
enum { pre_size = 131072, line_size = 4096, diffuser_size = 512, lines = 8, diffusers = 4 };

/* Each row of speakers (front and rear) has a left and a right side. */
enum { sides = 2, behind = 1, rows = 2 };

/* The low-pass filter saves the input and six stage outputs separately
   for even and odd frames. */
enum { low_pass_phases = 2, low_pass_states = 7, room_rate = sound_output_rate / low_pass_phases };

/* These four delays are in frames. When diffusion is on, four all-pass
   filters spread the input out in time after the room filters its highs.
   They leave its spectrum unchanged. At full diffusion they turn one click
   into dozens of returns within about 10 ms. None exceeds a quarter of
   the original click. Both the early reflections and the late field use
   this sound. At full diffusion, neither returns an isolated copy of the input.
   A lone copy of a footstep or a shot a few tens of milliseconds
   later sounds like a second footstep or shot. */
static const unsigned diffuser_delay[diffusers] = {31, 79, 151, 293};

/* All four outputs share the early reflections. The game sets the first
   delay and the time from there to the late field. Each later reflection
   is a fraction of that interval away, at a fraction of the first's level. */
enum { taps = 5 };
static const double tap_place[taps] = {0, .067, .105, .174, .240};
static const double tap_gain[taps] = {1, .52, .57, .54, .60};

/* Each of the eight delay lines feeds back into all eight. Each
   speaker taps four lines, reversing the sign of one. The front left
   takes the first four and the front right the last four. The rear
   speakers swap groups and tap the lines at different points.
   LINE_LENGTH is in frames. LINE_PLACE is a fraction of that length.
   The taps spread the first returns over roughly the time it takes
   sound to travel through the shortest line. */
static const unsigned line_length[lines] = {1429, 1723, 1877, 2137, 1493, 1747, 1933, 2203};
static const double line_place[rows][lines] = {
    {0, .26, .47, .61, .03, .22, .43, .65}, {.12, .35, .57, .07, .15, .31, .53, .05}};
static const double line_sign[lines] = {1, 1, -1, 1, 1, -1, 1, 1};

/* Line k receives output line_mix[k] from mix_ends. With the outputs
   in their original order, echoes that cross the same two lines in
   opposite orders arrive together and reinforce each other, giving
   four lines more power. This order reduces the imbalance between
   left and right. How much remains depends on the room settings. */
static const unsigned line_mix[lines] = {2, 4, 7, 6, 1, 0, 3, 5};

struct line {
    float past[line_size];
    unsigned length, place[rows];
    struct sound_bands gain; /* low and high gains for one trip through the line */
    struct sound_split band[low_pass_phases];
};

struct sound_reverb {
    uint32_t frame;
    /* Consecutive frames in which the room writes only zeros to its
       delay lines and all four outputs. */
    uint32_t quiet;
    unsigned late_delay, tap[taps];
    double level, rolloff, early, late, diffusion;
    double late_normalization; /* compensates for the combined power of four lines */
    float pre[pre_size];    /* input after the all-pass filters, whose delay lines are in SCATTER */
    float scatter[diffusers][diffuser_size];
    struct line line[lines];
    int filter_input;
    double input_step, input_previous, input_low;
    double low_pass[low_pass_phases][low_pass_states];
};

static double bound(double value, double low, double high)
{
    return fmax(low, fmin(high, isfinite(value) ? value : low));
}

/* Converts a return level to a gain, which can exceed 1. */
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

    /* Maximum I3DL2 levels in hundredths of a decibel. */
    enum { max_reflections = 1000, max_reverb = 2000 };
    r->level = sound_level(p->lRoom);
    r->rolloff = fmin(fmax(0, p->flRoomRolloffFactor), FLT_MAX);
    r->early = return_gain(p->lReflections, max_reflections);
    r->late = return_gain(p->lReverb, max_reverb);
    unsigned early_delay = (unsigned)lrint(sound_output_rate * bound(p->flReflectionsDelay, 0, 1));
    double span = sound_output_rate * bound(p->flReverbDelay, 0, 1);
    r->late_delay = early_delay + (unsigned)lrint(span);
    for (unsigned k = 0; k < taps; ++k)
        r->tap[k] = early_delay + (unsigned)lrint(span * tap_place[k]);

    /* The input loses high frequencies before the all-pass filters spread it in time. */
    const double max_diffusion_gain = .7;
    double diffusion = max_diffusion_gain * bound(p->flDiffusion, 0, 100) / 100;
    if (!r->diffusion && diffusion)
        memset(r->scatter, 0, sizeof(r->scatter));
    r->diffusion = diffusion;
    double reference = p->flHFReference > 0 ? bound(p->flHFReference, 30, 20000) : 5000;
    /* The room input has its own 48 kHz filter, shared by the early
       reflections and the late echo. It averages two successive inputs. */
    double ratio = fmax(sound_level(p->lRoomHF), .001);
    r->filter_input = ratio < .9999;
    r->input_step = 7. / 8;
    if (r->filter_input) {
        double tangent = tan(3.14159265358979323846 * reference / sound_output_rate);
        tangent *= ratio / sqrt(1 - ratio * ratio);
        r->input_step = tangent / (1 + tangent);
    }

    /* Higher density shortens the late field's delay lines. Each line loses
       the share of the sound that decays during one trip through it.
       The game's decay time is the time for the level to fall by 60 dB. */
    const double gain_after_60_db = .001;
    const double max_shortening = .45;
    double spacing = 1 - max_shortening * bound(p->flDensity, 0, 100) / 100;
    double decay = bound(p->flDecayTime, .05, 30);
    double hf_decay = decay * bound(p->flDecayHFRatio, .1, 1);
    double sum_squared_gains = 0;
    for (unsigned k = 0; k < lines; ++k) {
        struct line *l = &r->line[k];
        l->length = (unsigned)lrint(line_length[k] * spacing);
        for (unsigned row = 0; row < rows; ++row)
            l->place[row] = (unsigned)lrint(l->length * line_place[row][k]);
        double seconds = (double)l->length / sound_output_rate;
        sound_bands_set(&l->gain, pow(gain_after_60_db, seconds / decay),
                        pow(gain_after_60_db, seconds / hf_decay), fmin(reference, room_rate / 2), room_rate);
        /* Round the product before adding it, including on hosts with fused multiply-add. */
        double power = l->gain.low * l->gain.low;
        sum_squared_gains += power;
    }
    /* Set the late field's gain from an estimate of its low-frequency
       power. This keeps a longer decay from making the echo louder.
       Count the input power as 1 and assume the returning sounds are
       unrelated, so their powers add. Each line receives the input and
       one eighth of the power from all eight ends. With mean squared
       gain g, the successive returns contribute g, g squared and so on,
       adding g / (1 - g) to the input power. Each output takes four
       lines. */
    double mean_squared_gain = sum_squared_gains / lines;
    double power_per_line = 1 + mean_squared_gain / (1 - mean_squared_gain);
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
    int audible = fabsf(stored) >= FLT_MIN;
    *sounding |= audible;
    return audible ? stored : 0;
}

/* Adds FRAMES samples from LINE to SUM, starting at FROM and scaling
   by GAIN. Split the block in two if it wraps around the line. */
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

/* Returns the room input filtered at 12 kHz. This keeps the bandwidth
   of the console's 24 kHz room at the mixer's 48 kHz rate. The filter
   averages two all-pass paths, the second one frame late. They agree
   below 11.5 kHz and cancel above 12.5 kHz (over 60 dB down).
   Each stage gives y[n] = x[n-2] + c * (x[n] - y[n-2]).
   A, C, E form one path and B, D, F the other. PAST holds their
   input and outputs from two frames ago. */
static double room_low_pass(struct sound_reverb *r, unsigned frame, double input)
{
    double *past = r->low_pass[frame & 1];
    double a = past[0] + .093996923 * (input - past[1]);
    double b = past[0] + .314768681 * (input - past[2]);
    double c = past[1] + .550630748 * (a - past[3]);
    double d = past[2] + .736725870 * (b - past[4]);
    double e = past[3] + .866022449 * (c - past[5]);
    double f = past[4] + .958755305 * (d - past[6]);
    past[0] = input;
    past[1] = a;
    past[2] = b;
    past[3] = c;
    past[4] = d;
    past[5] = e;
    past[6] = f;
    return (e + r->low_pass[(frame + 1) & 1][6]) * .5;
}

/* Mixes both sides to mono, filters the highs and spreads the sound in
   time. PRE holds the result for the reflections and the late field.
   Sets SOUNDING for each frame that wrote a nonzero sample, clearing
   it for the rest. */
static void diffuse_input(struct sound_reverb *r, const struct sound_pair *in, int *sounding, unsigned frames)
{
    uint32_t start = r->frame;
    double step = r->input_step, low = r->input_low, previous = r->input_previous;
    double mono[sound_block_frames];
    for (unsigned i = 0; i < frames; ++i) {
        double v = (in[i].left + in[i].right) / 2;
        low = step * (v + previous) + (1 - 2 * step) * low;
        previous = v;
        mono[i] = room_low_pass(r, start + i, r->filter_input ? low : v);
        sounding[i] = 0;
    }
    sound_settle(&low);
    r->input_low = low;
    r->input_previous = previous;
    for (unsigned i = 0; i < low_pass_phases; ++i)
        for (unsigned j = 0; j < low_pass_states; ++j)
            sound_settle(&r->low_pass[i][j]);
    if (r->diffusion) {
        double diffusion = r->diffusion;
        for (unsigned k = 0; k < diffusers; ++k) {
            float *line = r->scatter[k];
            unsigned delay = diffuser_delay[k];
            for (unsigned i = 0; i < frames; ++i) {
                double past = line[(start + i - delay) & (diffuser_size - 1)];
                double y = past - diffusion * mono[i];
                line[(start + i) & (diffuser_size - 1)] = line_value(mono[i] + diffusion * y, &sounding[i]);
                mono[i] = y;
            }
        }
    }
    for (unsigned i = 0; i < frames; ++i)
        r->pre[(start + i) & (pre_size - 1)] = line_value(mono[i], &sounding[i]);
}

/* Mixes the line ends and feeds them back with the delayed input.
   Even the shortest line holds more than a block, so we can read
   all the ends before writing any new samples. */
static void step_feedback_lines(struct sound_reverb *r, int *sounding, unsigned frames)
{
    static const double part = 0.35355339059327379; /* the root of an eighth */
    uint32_t start = r->frame;
    double late_input[sound_block_frames], end[lines][sound_block_frames];
    for (unsigned k = 0; k < lines; ++k) {
        struct line *l = &r->line[k];
        double high = part * l->gain.high, rest = part * l->gain.low - high, step = l->gain.step;
        uint32_t from = start - l->length;
        /* At 48 kHz the previous sample of the 24 kHz filter is two
           frames back. Keep even and odd histories across short blocks. */
        struct sound_split *band = l->band;
        for (unsigned i = 0; i < frames; ++i) {
            double past = l->past[(from + i) & (line_size - 1)];
            end[k][i] = past * high + sound_low_band(&band[(start + i) & 1], past, step) * rest;
        }
        sound_settle(&band[0].low);
        sound_settle(&band[1].low);
    }
    mix_ends(end, frames);
    memset(late_input, 0, frames * sizeof(*late_input));
    add_line(late_input, r->pre, pre_size, start - r->late_delay, 1, frames);
    for (unsigned k = 0; k < lines; ++k) {
        float *past = r->line[k].past;
        const double *back = end[line_mix[k]];
        for (unsigned i = 0; i < frames; ++i)
            past[(start + i) & (line_size - 1)] = line_value(late_input[i] + back[i], &sounding[i]);
    }
}

/* The room's four outputs: the early reflections out of PRE and the late field
   out of the lines. */
static void mix_outputs(struct sound_reverb *r, struct sound_pair *wet, struct sound_pair *wet_behind,
                        int *sounding, unsigned frames)
{
    uint32_t start = r->frame;
    double early[sound_block_frames];
    memset(early, 0, frames * sizeof(*early));
    for (unsigned k = 0; k < taps; ++k)
        add_line(early, r->pre, pre_size, start - r->tap[k], r->level * r->early * tap_gain[k], frames);
    if (!r->late) {
        for (unsigned i = 0; i < frames; ++i) {
            sounding[i] |= early[i] != 0;
            wet[i] = wet_behind[i] = (struct sound_pair){early[i], early[i]};
        }
        return;
    }
    for (unsigned row = 0; row < rows; ++row) {
        struct sound_pair *to = row == behind ? wet_behind : wet;
        for (unsigned side = 0; side < sides; ++side) {
            unsigned bank = row == behind ? !side : side;
            double out[sound_block_frames];
            memcpy(out, early, frames * sizeof(*out));
            for (unsigned k = bank * lines / 2; k < (bank + 1) * lines / 2; ++k)
                add_line(out, r->line[k].past, line_size, start - r->line[k].place[row],
                         r->level * r->late * r->late_normalization * line_sign[k], frames);
            for (unsigned i = 0; i < frames; ++i) {
                sounding[i] |= out[i] != 0;
                if (side)
                    to[i].right = out[i];
                else
                    to[i].left = out[i];
            }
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

/* Whether a block of the room can be left out: the room has written only zeros
   for as long as its longest line, its filters hold nothing and nothing comes
   in. It would give zeros and leave its lines as they are. */
static int room_still(const struct sound_reverb *r, const struct sound_pair *in, unsigned frames)
{
    if (r->quiet < pre_size)
        return 0;
    if (r->input_low != 0 || r->input_previous != 0)
        return 0;
    for (unsigned i = 0; i < low_pass_phases; ++i)
        for (unsigned j = 0; j < low_pass_states; ++j)
            if (r->low_pass[i][j] != 0)
                return 0;
    for (unsigned k = 0; k < lines; ++k)
        if (r->line[k].band[0].low != 0 || r->line[k].band[1].low != 0)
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
