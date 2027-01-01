/* The game sends radio speech to a separate bin. The port bends the
   wave between two equalizers, then applies the output level. The game
   sets both equalizers and the level. The curve is the port's own.
   See docs/mixing.md, "Speech by radio". */
#include "state.h"
#include <math.h>

/* The seven numbers that follow the effect's type in the game's description (sound_effect_build_component_block).
   HZ is the middle of an equalizer's band. The lower the quality, the wider the band. */
struct equalizer_settings { float hz, boost_db, quality; };
struct distortion_settings { float level; struct equalizer_settings equalizer[2]; };

/* Turns on the distortion and updates both equalizers. Keep their sample
   history to avoid a click when settings change in mid-speech. */
void sound_distortion_set(struct sound_distortion *d, const DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION *desc)
{
    struct distortion_settings settings;
    memcpy(&settings, (const BYTE *)desc + sizeof(desc->effectType), sizeof(settings));
    d->on = 1;
    d->level = settings.level;
    for (unsigned i = 0; i < 2; ++i) {
        const struct equalizer_settings *band = &settings.equalizer[i];
        /* The radio uses sinh(1 / (2 Q)) where sound_peak_set uses 1 / (2 Q).
           Give it the equivalent Q. The port's Windows math calls include
           exp but lack sinh. Level tags allow Q up to 30. Keep the
           lower limit at .2 for the width and decay of a broad band. */
        double q = fmin(30, fmax(.2, band->quality));
        double e = exp(.5 / q);
        double quality = 1 / (e - 1 / e);
        sound_peak_set(&d->equalizer[i], band->hz, pow(10, band->boost_db / 20), quality);
    }
}

/* Bends one sample, with 1 at full scale. For magnitudes well above
   SMALL, take roughly the square root and keep the sign. This adds
   overtones and lifts quiet speech. Near zero the gain levels off at
   16 so the faintest noise in a pause stays quiet. */
static double bent(double wave)
{
    const double small = 1. / 256;
    return wave / sqrt(fabs(wave) + small);
}

/* Distorts a block in place. Both sides get the same sound. */
void sound_distortion_apply(struct sound_distortion *d, struct sound_pair *samples, unsigned frames)
{
    enum { full_scale = 32768 };
    for (unsigned i = 0; i < frames; ++i) {
        double wave = (samples[i].left + samples[i].right) / 2 / full_scale;
        wave = bent(sound_biquad_step(&d->equalizer[0], wave));
        wave = sound_biquad_step(&d->equalizer[1], wave) * d->level * full_scale;
        /* A narrower band can amplify the saved history. Limit only the output. */
        wave = fmax(-full_scale, fmin(full_scale, wave));
        samples[i] = (struct sound_pair){wave, wave};
    }
    sound_biquad_settle(&d->equalizer[0]);
    sound_biquad_settle(&d->equalizer[1]);
}

/* Returns 1 while an equalizer has sound to play after the speech ends. */
int sound_distortion_tail(const struct sound_distortion *d)
{
    return sound_biquad_rings(&d->equalizer[0]) || sound_biquad_rings(&d->equalizer[1]);
}
