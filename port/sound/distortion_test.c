/* A click through both radio equalizers must stay finite and within
   full scale even when the quality is invalid.

   clang -std=c99 -fms-extensions -Wno-ignored-attributes -Iport/platform \
     port/sound/distortion_test.c port/sound/distortion.c port/sound/filter.c \
     -lm -o build/distortion_test && build/distortion_test
*/
#include "state.h"
#include <stdio.h>

static void set_quality(struct sound_distortion *radio, float quality)
{
    /* The level and two sets of frequency, gain in dB and quality
       follow the effect type. */
    const float settings[] = {.25f, 120, -30, quality, 80, -30, quality};
    enum { distortion_kind = 4 };   /* effects.c */
    DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION desc = {.effectType = distortion_kind};
    memcpy((BYTE *)&desc + sizeof(desc.effectType), settings, sizeof(settings));
    sound_distortion_set(radio, &desc);
}

/* Return the first sample, or zero on failure. */
static double plays_click(float quality)
{
    struct sound_distortion radio = {0};
    set_quality(&radio, quality);

    struct sound_pair samples[sound_block_frames] = {{32768, 32768}};
    sound_distortion_apply(&radio, samples, sound_block_frames);
    for (unsigned i = 0; i < sound_block_frames; ++i)
        if (samples[i].right != samples[i].left || !isfinite(samples[i].left) || fabs(samples[i].left) > 32768)
            return 0;
    double first = samples[0].left;

    /* Switching mid-speech to this quality must stay finite and decay to silence. */
    memset(&radio, 0, sizeof(radio));
    set_quality(&radio, .5f);
    struct sound_pair click = {32768, 32768};
    sound_distortion_apply(&radio, &click, 1);
    set_quality(&radio, quality);
    for (unsigned block = 0; block < 3u * sound_output_rate / sound_block_frames; ++block) {
        memset(samples, 0, sizeof(samples));
        sound_distortion_apply(&radio, samples, sound_block_frames);
        for (unsigned i = 0; i < sound_block_frames; ++i)
            if (samples[i].right != samples[i].left || !isfinite(samples[i].left) || fabs(samples[i].left) > 32768)
                return 0;
    }
    return sound_distortion_tail(&radio) ? 0 : first;
}

int main(void)
{
    /* A narrower cut lets more of the click through. Outside the range
       the response must match the nearest end, with NaN at the low end. */
    double low = plays_click(.001f), last = plays_click(.2f);
    if (!low || !last)
        return 1;
    for (int tenth = 3; tenth <= 300; ++tenth) {
        float quality = tenth / 10.f;
        double first = plays_click(quality);
        if (first <= last) {
            fprintf(stderr, "Invalid radio output at quality %g\n", quality);
            return 1;
        }
        last = first;
    }
    const float qualities[] = {0, -.5f, .0005f, NAN, 100, 1e16f, INFINITY};
    for (unsigned i = 0; i < sizeof(qualities) / sizeof(qualities[0]); ++i)
        if (plays_click(qualities[i]) != (qualities[i] > 30 ? last : low)) {
            fprintf(stderr, "Wrong radio limit at quality %g\n", qualities[i]);
            return 1;
        }
    return 0;
}
