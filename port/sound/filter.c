/* Applies the driver's low-pass and peaking filters to each channel.
   sound_filter_apply runs one or two biquads, filters that keep the last
   two input and output samples. distortion.c uses the peaking one too. */
#include "state.h"
#include "lanes.h"
#include <math.h>

static const double pi = 3.14159265358979323846;

/* Reads the low 16 bits as a signed frequency offset. */
static inline __attribute__((always_inline)) int signed_frequency_word(DWORD word)
{
    int value = word & 0xffff;
    return value >= 32768 ? value - 65536 : value;
}

/* Returns the middle of the peaking filter's band in hertz, from 30 to 8,000.
   WORD comes from the game's helper. It is the logarithm of twice the sine of
   half the frequency's angle, with 4,096 steps an octave: 5,909.2788 to one
   natural logarithm. */
static double frequency(DWORD word)
{
    int log_word = signed_frequency_word(word);
    double sine = 0.5 * exp(fmin(0, log_word) / 5909.2788);
    double hz = sound_output_rate * asin(sine) / pi;
    return fmax(30, fmin(8000, hz));
}

/* Returns the peak's gain. The word gives the change from 1 in units
   of 1/8192. Words from 0 up raise the gain, to just under 5. A word of
   0xc000 gives 1 again, and higher words reduce the gain. */
static double peak_gain(DWORD word)
{
    int value = word & 0xffff;
    if (value >= 0xc000)
        value = 0xc000 - value;
    return 1 + fmax(-8191, fmin(32767, value)) / 8192;
}

/* Sets the low-pass coefficients from the game's cutoff and resonance words and the cutoff shift.
   The section gives the low output of a state variable filter with two integrators. Each frame follows

     band += step * (x - low - damping * band);  low += step * band

   sound_filter_frequency_coefficient encodes twice the sine of half the cutoff angle
   on a logarithmic scale of 4,096 steps per octave. SHIFT is in octaves.
   The mixer limits the shifted logarithm to the range from -8 to 0, so the
   step ranges from 1/256 to 1. At 8,000 Hz and above the word is zero,
   so the step is one unless the cutoff shifts down. Without resonance
   the output then follows the input frame for frame.

   sound_filter_gain_coefficient gives the inverse resonance in units of 1/32768.
   Damping ranges from the value for the game's strongest resonance (22.5 dB)
   to critical damping (2 - step). */
static void design_low_pass(struct sound_biquad *s, const DWORD *pair, double shift)
{
    enum { minimum_log_step = -8 };
    int log_word = signed_frequency_word(pair[0]);
    double step = exp2(fmax(minimum_log_step, fmin(0, fmin(0, log_word) / 4096.0 + shift)));
    /* The loop reaches critical damping at 2 - step. */
    double damping = fmin(2 - step, fmax(pow(10, -22.5 / 20), (pair[1] & 0xffff) / 32768.0));
    /* Keep BAND unchanged when the step changes. The difference between
       the last two LOW values is BAND times the old step, sqrt(b0).
       Adjust y2 so the difference uses the new step. */
    if (s->b0 > 0)
        s->y2 = s->y1 - (s->y1 - s->y2) * step / sqrt(s->b0);
    s->b0 = step * step;
    s->b1 = s->b2 = 0;
    s->a1 = step * damping + step * step - 2;
    s->a2 = 1 - step * damping;
}

/* Sets the coefficients of the peaking filter from the Audio EQ Cookbook
   linked in docs/mixing.md. HZ is the middle of the band that it changes,
   GAIN what it multiplies a tone there with, and the lower QUALITY is, the
   wider is the band. Divide the coefficients by a0 so the leading
   denominator coefficient is 1. */
void sound_peak_set(struct sound_biquad *s, double hz, double gain, double quality)
{
    double angle = 2 * pi * hz / sound_output_rate;
    double cosine = cos(angle);
    double alpha = 0.5 * sin(angle) / quality;
    double a = sqrt(gain);
    double a0 = 1 + alpha / a;
    s->a1 = -2 * cosine / a0;
    s->a2 = (1 - alpha / a) / a0;
    s->b0 = (1 + alpha * a) / a0;
    s->b1 = s->a1;
    s->b2 = (1 - alpha * a) / a0;
}

static int open_low_pass(const struct sound_biquad *s)
{
    return s->b0 == 1 && s->b1 == 0 && s->b2 == 0 && s->a1 == 0 && s->a2 == 0;
}

/* Configures filter F from D and returns whether the samples need filtering.
   DSFILTER_MODE_MULTI gives a sound of one channel both filters, one stage
   each. With two channels that mode filters nothing.
   The four coefficient words are two pairs. With two channels each side has
   its own pair. With one channel the first pair serves both sides, and the
   second is the peak's in DSFILTER_MODE_MULTI.
   A low-pass alone at its highest cutoff without resonance on both channels
   keeps its channel count but needs no stage. */
static int prepare(struct sound_filter *f, const DSFILTERDESC *d, unsigned channels, double shift)
{
    int combined = d->dwMode == DSFILTER_MODE_MULTI && channels == 1;
    if (!combined && d->dwMode != DSFILTER_MODE_DLS2 && d->dwMode != DSFILTER_MODE_PARAMEQ) {
        if (f->channels)
            memset(f, 0, sizeof(*f));
        return 0;
    }
    if (d->dwMode == DSFILTER_MODE_PARAMEQ)
        shift = 0;
    int fresh = channels != f->channels || d->dwMode != f->applied.dwMode;
    if (fresh)
        memset(f, 0, sizeof(*f));
    if (fresh || shift != f->shift || memcmp(d, &f->applied, sizeof(*d))) {
        f->applied = *d;
        f->channels = channels;
        f->shift = shift;
        double quality = 1 + (d->dwQCoefficient < 7 ? d->dwQCoefficient : 7);
        for (unsigned ch = 0; ch < 2; ++ch) {
            const DWORD *pair = d->adwCoefficients + (channels == 2 ? ch * 2 : 0);
            if (d->dwMode == DSFILTER_MODE_PARAMEQ)
                sound_peak_set(&f->section[ch][0], frequency(pair[0]), peak_gain(pair[1]), quality);
            else
                design_low_pass(&f->section[ch][0], pair, shift);
            if (combined)
                sound_peak_set(&f->section[ch][1], frequency(pair[2]), peak_gain(pair[3]), quality);
        }
        f->stages = combined ? 2 : !open_low_pass(&f->section[0][0]) || !open_low_pass(&f->section[1][0]);
    }
    return f->stages != 0;
}

/* Keeps the two most recent outputs of an open low-pass (open_low_pass).
   The samples pass through unchanged. If the block has only one frame,
   the older output is the previous output or zero after a reset. The filter resumes
   from these outputs when its cutoff falls. An off filter keeps nothing. */
static void pass(struct sound_filter *f, const struct sound_pair *samples, unsigned frames)
{
    if (!f->channels)
        return;
    struct sound_biquad *left = &f->section[0][0], *right = &f->section[1][0];
    for (unsigned i = frames < 2 ? 0 : frames - 2; i < frames; ++i) {
        left->y2 = left->y1;
        left->y1 = samples[i].left;
        right->y2 = right->y1;
        right->y1 = samples[i].right;
    }
}

/* Sets what a filter keeps of its output to zero where it is too small for
   a normal float, once per block (sound_settle). */
void sound_biquad_settle(struct sound_biquad *s)
{
    sound_settle(&s->y1);
    sound_settle(&s->y2);
}

/* Runs the samples through every stage of the filter. */
static void run(struct sound_filter *f, struct sound_pair *samples, unsigned frames)
{
    for (unsigned stage = 0; stage < f->stages; ++stage) {
        /* sound_biquad_step on both channels together. Keep the four
           delays in registers until the end of this stage. */
        struct sound_biquad *left = &f->section[0][stage], *right = &f->section[1][stage];
        lanes b0 = {left->b0, right->b0}, b1 = {left->b1, right->b1}, b2 = {left->b2, right->b2};
        lanes a1 = {left->a1, right->a1}, a2 = {left->a2, right->a2};
        lanes x1 = {left->x1, right->x1}, x2 = {left->x2, right->x2};
        lanes y1 = {left->y1, right->y1}, y2 = {left->y2, right->y2};
        for (unsigned i = 0; i < frames; ++i) {
            lanes x = lanes_from(&samples[i]);
            lanes y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1;
            x1 = x;
            y2 = y1;
            y1 = y;
            lanes_to(&samples[i], y);
        }
        left->x1 = x1[0];
        left->x2 = x2[0];
        left->y1 = y1[0];
        left->y2 = y2[0];
        right->x1 = x1[1];
        right->x2 = x2[1];
        right->y1 = y1[1];
        right->y2 = y2[1];
        sound_biquad_settle(left);
        sound_biquad_settle(right);
    }
}

void sound_filter_apply(struct sound_filter *f, const DSFILTERDESC *d, unsigned channels,
                        double shift, struct sound_pair *samples, unsigned frames)
{
    if (prepare(f, d, channels, shift))
        run(f, samples, frames);
    else
        pass(f, samples, frames);
}

/* A filter stops at or below this residual level, also used in environment.c. */
const double sound_filter_tail_threshold = 0.000001;

/* Returns 1 while one stage has sound to play after the source ends. */
int sound_biquad_rings(const struct sound_biquad *s)
{
    return fabs(s->x1) + fabs(s->x2) + fabs(s->y1) + fabs(s->y2) > sound_filter_tail_threshold;
}

/* Returns 1 while any stage has sound to play after the source ends. */
int sound_filter_tail(const struct sound_filter *filter)
{
    for (unsigned ch = 0; ch < 2; ++ch)
        for (unsigned stage = 0; stage < filter->stages; ++stage)
            if (sound_biquad_rings(&filter->section[ch][stage]))
                return 1;
    return 0;
}
