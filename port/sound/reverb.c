/* Two stereo Schroeder rooms with early reflections and frequency-dependent decay. */
#include "state.h"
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
    unsigned early_delay, late_delay;
    double level, high, rolloff, early, late, diffusion, crossover;
    float pre[pre_size];
    struct comb comb[2][combs];
    float scatter[2][diffusers][diffuser_size];
    struct sound_split output_band[2];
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
    r->high = sound_level(p->lRoomHF);
    r->rolloff = fmax(0, p->flRoomRolloffFactor);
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

static double late_field(struct sound_reverb *r, unsigned ch, double input)
{
    double sum = 0;
    unsigned pos = r->frame & (comb_size - 1);
    for (unsigned i = 0; i < combs; ++i) {
        struct comb *c = &r->comb[ch][i];
        double past = c->line[(r->frame - c->length) & (comb_size - 1)];
        double low = sound_low_band(&c->band, past, r->crossover);
        double value = input + past * c->high_gain + low * (c->low_gain - c->high_gain);
        c->line[pos] = (float)value;
        sum += value;
    }
    double x = sum / combs;
    if (r->diffusion) {
        static const unsigned delays[2][diffusers] = {{211, 73}, {223, 83}};
        for (unsigned i = 0; i < diffusers; ++i) {
            float *line = r->scatter[ch][i];
            double past = line[(r->frame - delays[ch][i]) & (diffuser_size - 1)];
            double y = past - r->diffusion * x;
            line[r->frame & (diffuser_size - 1)] = (float)(x + r->diffusion * y);
            x = y;
        }
    }
    return x;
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
        for (unsigned i = 0; i < frames; ++i, ++r->frame) {
            struct sound_pair in = mix->send[group][i];
            r->pre[r->frame & (pre_size - 1)] = (float)((in.left + in.right) / 2);
            double early = r->early * r->pre[(r->frame - r->early_delay) & (pre_size - 1)];
            double late = r->pre[(r->frame - r->late_delay) & (pre_size - 1)];
            double out[2];
            for (unsigned ch = 0; ch < 2; ++ch) {
                double x = early + r->late * late_field(r, ch, late);
                double low = sound_low_band(&r->output_band[ch], x, r->crossover);
                out[ch] = r->level * (r->high * x + (1 - r->high) * low);
            }
            wet[i] = (struct sound_pair){out[0], out[1]};
        }
        sound_room_return(mix, group, wet, frames);
    }
}
