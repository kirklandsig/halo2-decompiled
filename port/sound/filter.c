/* Decode the driver's frequency and gain words into per-channel biquads. */
#include "state.h"
#include <math.h>

static const double pi = 3.14159265358979323846;

/* The corner or the middle that the game's helper put into a word, in hertz.
   The word is the logarithm of twice the sine of half its angle, with 4,096
   steps an octave: 5,909.2788 to one natural logarithm. */
static double frequency(DWORD word)
{
    int log_word = word & 0xffff;
    if (log_word >= 32768)
        log_word -= 65536;
    double sine = 0.5 * exp(fmin(0, log_word) / 5909.2788);
    double hz = sound_output_rate * asin(sine) / pi;
    return fmax(30, fmin(8000, hz));
}

/* A peak's gain, of which the word holds what is over 1, in parts of 8,192. A
   word from 0xc000 up is a cut. */
static double peak_gain(DWORD word)
{
    int value = word & 0xffff;
    if (value >= 0xc000)
        value = 0xc000 - value;
    return 1 + fmax(-8191, fmin(32767, value)) / 8192;
}

/* The low-pass is the loop of two integrators (the state variable filter of
   the open literature), whose two tuning numbers are what the game's
   helpers make: twice the sine of half the corner's angle, which the first
   word holds as a logarithm of 4,096 steps an octave, and the inverse of the
   resonance. For each frame the loop takes

     band += step * (x - low - damping * band);  low += step * band

   and gives LOW; written with the last two of those, that is the section
   below. The corner's end, 8,000 Hz, is a step of one: with no resonance the
   loop then gives back what it is given, frame for frame, so the word 0,
   which the helper returns for every corner from 8,000 Hz up, is no filter
   at all unless the cutoff shifts down. A damping over the critical one,
   2 - step, is held to it, and one
   under the game's strongest resonance, 22.5 dB, to that. */
static void design_low_pass(struct sound_biquad *s, const DWORD *pair, double shift)
{
    int log_word = pair[0] & 0xffff;
    if (log_word >= 32768)
        log_word -= 65536;
    double step = exp2(fmax(-8, fmin(0, fmin(0, log_word) / 4096.0 + shift)));
    double damping = fmin(2 - step, fmax(pow(10, -22.5 / 20), (pair[1] & 0xffff) / 32768.0));
    /* the loop holds BAND, not the difference it made of LOW: a new step makes another of it */
    if (s->b0 > 0)
        s->y2 = s->y1 - (s->y1 - s->y2) * step / sqrt(s->b0);
    s->b0 = step * step;
    s->b1 = s->b2 = 0;
    s->a1 = step * damping + step * step - 2;
    s->a2 = 1 - step * damping;
}

/* The gain helper encodes a peak amplitude; the section is the cookbook's
   peaking one, with a normalized a0. */
static void design_peak(struct sound_biquad *s, const DWORD *pair, DWORD quality)
{
    double angle = 2 * pi * frequency(pair[0]) / sound_output_rate;
    double cosine = cos(angle);
    double alpha = 0.5 * sin(angle) / (1 + (quality < 7 ? quality : 7));
    double a = sqrt(peak_gain(pair[1]));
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

static double evaluate(struct sound_biquad *s, double x)
{
    double y = s->b0 * x + s->b1 * s->x1 + s->b2 * s->x2 - s->a1 * s->y1 - s->a2 * s->y2;
    s->x2 = s->x1;
    s->x1 = x;
    s->y2 = s->y1;
    s->y1 = y;
    return y;
}

/* Set F up for D: returns 0 when D leaves the samples as they are, which
   also a low-pass at its end without resonance does (no stage; it still has its channels). */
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
        for (unsigned ch = 0; ch < 2; ++ch) {
            const DWORD *pair = d->adwCoefficients + (channels == 2 ? ch * 2 : 0);
            if (d->dwMode == DSFILTER_MODE_PARAMEQ)
                design_peak(&f->section[ch][0], pair, d->dwQCoefficient);
            else
                design_low_pass(&f->section[ch][0], pair, shift);
            if (combined)
                design_peak(&f->section[ch][1], pair + 2, d->dwQCoefficient);
        }
        f->stages = combined ? 2 : !open_low_pass(&f->section[0][0]) || !open_low_pass(&f->section[1][0]);
    }
    return f->stages != 0;
}

/* What an open low-pass keeps of the samples it leaves alone: the last two,
   from which it goes on when its corner comes down. */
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

static void settle(struct sound_filter *f)
{
    for (unsigned ch = 0; ch < 2; ++ch)
        for (unsigned stage = 0; stage < f->stages; ++stage) {
            sound_settle(&f->section[ch][stage].y1);
            sound_settle(&f->section[ch][stage].y2);
        }
}

static void run(struct sound_filter *f, struct sound_pair *samples, unsigned frames)
{
    for (unsigned stage = 0; stage < f->stages; ++stage) {
        for (unsigned i = 0; i < frames; ++i) {
            samples[i].left = evaluate(&f->section[0][stage], samples[i].left);
            samples[i].right = evaluate(&f->section[1][stage], samples[i].right);
        }
    }
    settle(f);
}

void sound_filter_apply(struct sound_filter *f, const DSFILTERDESC *d, unsigned channels,
                        double shift, struct sound_pair *samples, unsigned frames)
{
    if (prepare(f, d, channels, shift))
        run(f, samples, frames);
    else
        pass(f, samples, frames);
}

/* A bus's two paths: the same as sound_filter_apply on FIRST and A, then
   on SECOND and B (two filters and two blocks apart), to the bit. Each
   filter sees the same values in the same order; only the two filters'
   steps are taken side by side, so the processor overlaps four chains of
   arithmetic where it had two. */
void sound_filter_apply_two(struct sound_filter *first, struct sound_filter *second, const DSFILTERDESC *d,
                            unsigned channels, double shift, struct sound_pair *a, struct sound_pair *b,
                            unsigned frames)
{
    int run_first = prepare(first, d, channels, shift), run_second = prepare(second, d, channels, shift);
    if (!run_first || !run_second || first->stages != second->stages) {
        if (run_first)
            run(first, a, frames);
        else
            pass(first, a, frames);
        if (run_second)
            run(second, b, frames);
        else
            pass(second, b, frames);
        return;
    }
    for (unsigned stage = 0; stage < first->stages; ++stage) {
        struct sound_biquad *fl = &first->section[0][stage], *fr = &first->section[1][stage];
        struct sound_biquad *sl = &second->section[0][stage], *sr = &second->section[1][stage];
        for (unsigned i = 0; i < frames; ++i) {
            a[i].left = evaluate(fl, a[i].left);
            a[i].right = evaluate(fr, a[i].right);
            b[i].left = evaluate(sl, b[i].left);
            b[i].right = evaluate(sr, b[i].right);
        }
    }
    settle(first);
    settle(second);
}

int sound_filter_tail(const struct sound_filter *filter)
{
    for (unsigned ch = 0; ch < 2; ++ch)
        for (unsigned j = 0; j < filter->stages; ++j) {
            const struct sound_biquad *s = &filter->section[ch][j];
            if (fabs(s->x1) + fabs(s->x2) + fabs(s->y1) + fabs(s->y2) > 0.000001)
                return 1;
        }
    return 0;
}
