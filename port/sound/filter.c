/* Decode the driver's frequency and gain words into per-channel biquads. */
#include "state.h"
#include <math.h>

static const double pi = 3.14159265358979323846;

static double frequency(DWORD word, double octaves)
{
    int log_word = word & 0xffff;
    if (log_word >= 32768)
        log_word -= 65536;
    double sine = 0.5 * exp(fmin(0, log_word) / 5909.2788);
    double hz = sound_output_rate * asin(sine) / pi;
    hz = fmax(30, fmin(8000, hz));
    return fmax(30, fmin(8000, hz * exp2(octaves)));
}

static double peak_gain(DWORD word)
{
    int value = word & 0xffff;
    if (value >= 0xc000)
        value = 0xc000 - value;
    return 1 + fmax(-8191, fmin(32767, value)) / 8192;
}

/* The gain helpers encode a peak amplitude or the inverse of a resonance.
   The cookbook low-pass and peaking sections both use a normalized a0. */
static void design(struct sound_biquad *s, const DWORD *pair, DWORD quality, int peak, double shift)
{
    double angle = 2 * pi * frequency(pair[0], shift) / sound_output_rate;
    double cosine = cos(angle);
    double inverse_q = peak ? 1.0 / (1 + (quality < 7 ? quality : 7)) :
                              fmax(pow(10, -22.5 / 20), (pair[1] & 0xffff) / 32768.0);
    double alpha = 0.5 * sin(angle) * inverse_q;
    double a = peak ? sqrt(peak_gain(pair[1])) : 1;
    double a0 = 1 + alpha / a;
    s->a1 = -2 * cosine / a0;
    s->a2 = (1 - alpha / a) / a0;
    if (peak) {
        s->b0 = (1 + alpha * a) / a0;
        s->b1 = s->a1;
        s->b2 = (1 - alpha * a) / a0;
    } else {
        s->b0 = (1 - cosine) / (2 * a0);
        s->b1 = 2 * s->b0;
        s->b2 = s->b0;
    }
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

/* Set F up for D: returns 0 when D leaves the samples as they are. */
static int prepare(struct sound_filter *f, const DSFILTERDESC *d, unsigned channels, double shift)
{
    int combined = d->dwMode == DSFILTER_MODE_MULTI && channels == 1;
    if (!combined && d->dwMode != DSFILTER_MODE_DLS2 && d->dwMode != DSFILTER_MODE_PARAMEQ) {
        if (f->stages)
            memset(f, 0, sizeof(*f));
        return 0;
    }
    if (d->dwMode == DSFILTER_MODE_PARAMEQ)
        shift = 0;
    if (channels != f->channels || d->dwMode != f->applied.dwMode)
        memset(f, 0, sizeof(*f));
    if (!f->stages || shift != f->shift || memcmp(d, &f->applied, sizeof(*d))) {
        f->applied = *d;
        f->channels = channels;
        f->shift = shift;
        f->stages = combined ? 2 : 1;
        for (unsigned ch = 0; ch < 2; ++ch) {
            const DWORD *pair = d->adwCoefficients + (channels == 2 ? ch * 2 : 0);
            design(&f->section[ch][0], pair, d->dwQCoefficient, d->dwMode == DSFILTER_MODE_PARAMEQ, shift);
            if (combined)
                design(&f->section[ch][1], pair + 2, d->dwQCoefficient, 1, 0);
        }
    }
    return 1;
}

static void run(struct sound_filter *f, struct sound_pair *samples, unsigned frames)
{
    for (unsigned stage = 0; stage < f->stages; ++stage) {
        for (unsigned i = 0; i < frames; ++i) {
            samples[i].left = evaluate(&f->section[0][stage], samples[i].left);
            samples[i].right = evaluate(&f->section[1][stage], samples[i].right);
        }
    }
}

void sound_filter_apply(struct sound_filter *f, const DSFILTERDESC *d, unsigned channels,
                        double shift, struct sound_pair *samples, unsigned frames)
{
    if (prepare(f, d, channels, shift))
        run(f, samples, frames);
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
        if (run_second)
            run(second, b, frames);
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
