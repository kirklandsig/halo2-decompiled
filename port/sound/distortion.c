/* The distortion of speech by radio (docs/mixing.md, "Speech by radio"). The game sends such a line to a bin of its
   own, and one of the effects in its image takes the sound from there: an equalizer, a curve that bends the wave,
   another equalizer and a level. The game sets the equalizers and the level. The curve is the port's own. */
#include "state.h"
#include <math.h>

/* The seven numbers that follow the effect's type in the game's description (sound_effect_build_component_block).
   HZ is the middle of an equalizer's band. The lower the quality, the wider the band. */
struct equalizer_settings { float hz, boost_db, quality; };
struct distortion_settings { float level; struct equalizer_settings equalizer[2]; };

/* Turns the distortion on with the game's level and its settings for the two equalizers. Each goes on from the samples it
   had last, since one that started from silence in mid-speech would click. */
void sound_distortion_set(struct sound_distortion *d, const DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION *desc)
{
    struct distortion_settings settings;
    memcpy(&settings, (const BYTE *)desc + sizeof(desc->effectType), sizeof(settings));
    d->on = 1;
    d->level = settings.level;
    for (unsigned i = 0; i < 2; ++i) {
        const struct equalizer_settings *band = &settings.equalizer[i];
        sound_peak_set(&d->equalizer[i], band->hz, pow(10, band->boost_db / 20), band->quality);
    }
}

/* Bends one sample, for a wave of 1 at full scale. Well above SMALL the result is about the square root of the sample's
   size, with the sample's sign: this adds overtones, which the stream's low-pass has taken from the speech, and lifts
   what is quiet. Well below SMALL it is about 16 times the sample and no more, or the least noise in a pause would be
   heard. */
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
