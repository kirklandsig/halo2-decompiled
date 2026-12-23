/* What lies under 10 Hz is taken out of the finished mix, as the last thing
   before the guard against full scale (mixer.c).

   Some of the game's own sounds of nature hold a slow swing under 20 Hz that
   nobody hears and that takes most of the output's 16 bits; two of them
   together went over full scale, and the guard then turned everything that
   is heard down for it. This is the port's own choice: the game has no such
   rule, and what a console's output did with the swing is not known here.
   HALO2_PORT_SOUND_DEEP=keep leaves the mix as it is, for a comparison and
   for test.py's exact checks, which read the mix as it was before this.

   Each speaker has a second order high pass of its own (Butterworth, 3 dB
   down at 10 Hz): 12 dB less at 5 Hz, 0.26 dB at 20 Hz, 0.02 dB at 40 Hz. It
   is written as the two integrators whose sum is the slow part, which stays
   exact where the corner is so far below the rate. All speakers have the
   same filter, so a sound keeps its place between them. The slow part starts
   from nothing and moves slowly, so taking it away adds no step where a
   sound begins or ends; after the last sound it runs out within a second. */
#include "state.h"
#include <math.h>
#include <stdlib.h>

enum { deep_hz = 10, speaker_pairs = 3 };

/* The integrators of a pair of speakers: the first follows how fast the slow
   part moves, the second the slow part itself. */
struct slow { struct sound_pair first, second; };
static struct slow slow[speaker_pairs];
static double into_first, into_second, rest;
static int keep;

void sound_deep_start(void)
{
    const char *text = getenv("HALO2_PORT_SOUND_DEEP");
    double g = tan(3.14159265358979323846 * deep_hz / sound_output_rate);
    keep = text && !strcmp(text, "keep");
    rest = 1 / (1 + g * (g + sqrt(2)));
    into_first = g * rest;
    into_second = g * into_first;
    memset(slow, 0, sizeof(slow));
}

static void take_away(struct slow *s, struct sound_pair *samples, unsigned frames)
{
    const double damping = sqrt(2);
    double first_left = s->first.left, first_right = s->first.right;
    double second_left = s->second.left, second_right = s->second.right;
    for (unsigned i = 0; i < frames; ++i) {
        double left = samples[i].left - second_left, right = samples[i].right - second_right;
        double speed_left = rest * first_left + into_first * left;
        double speed_right = rest * first_right + into_first * right;
        double part_left = into_first * first_left + into_second * left;
        double part_right = into_first * first_right + into_second * right;
        samples[i].left = left - part_left - damping * speed_left;
        samples[i].right = right - part_right - damping * speed_right;
        first_left = 2 * speed_left - first_left;
        first_right = 2 * speed_right - first_right;
        second_left += 2 * part_left;
        second_right += 2 * part_right;
    }
    s->first = (struct sound_pair){first_left, first_right};
    s->second = (struct sound_pair){second_left, second_right};
    /* Under a thousandth of a step the slow part is over: silence is then
       silence to the bit, and no sum of it runs into numbers too small for
       the processor's quick path. */
    if (fabs(first_left) + fabs(second_left) < 0.001)
        s->first.left = s->second.left = 0;
    if (fabs(first_right) + fabs(second_right) < 0.001)
        s->first.right = s->second.right = 0;
}

void sound_deep_take(struct sound_mix *mix, unsigned frames)
{
    if (keep)
        return;
    take_away(&slow[0], mix->dry, frames);
    if (mix->centre) {
        take_away(&slow[1], mix->centre, frames);
        take_away(&slow[2], mix->rear, frames);
    }
}
