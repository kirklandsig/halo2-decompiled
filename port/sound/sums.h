/* The gains that a block of samples is added to a sum with, and the calls
   that add it (sums.c). */
#ifndef PORT_SOUND_SUMS_H
#define PORT_SOUND_SUMS_H

#include "state.h"

/* Which channel of the input the two sides of a sum take: each its own, or
   both the same one. A mono bus can already carry different gains for each ear.
   A stereo voice sends its left and right channels in turn, in list order. */
enum input_channel { own_channel, left_channel, right_channel, input_channel_choices };

/* A path's gain for one block: TO, or a glide from FROM to TO over TOTAL
   frames, of which DONE came in the blocks before. A gain that does not
   glide, or has arrived, has DONE == TOTAL. */
struct path_gain {
    struct sound_pair from, to;
    unsigned done, total;
};

static inline struct path_gain plain_gain(struct sound_pair gain)
{
    return (struct path_gain){gain, gain, 0, 0};
}

/* The same for one side of a sum. */
struct side_gain {
    double from, to;
    unsigned done, total;
};

/* Gives the fraction of a straight-line glide still to go at frame K, zero
   at the last frame and after it. UNIT is one frame's share of the TOTAL
   frames. glide_gain gives the gain at that point. */
static inline double glide_back(unsigned k, unsigned total, double unit)
{
    return k < total ? (double)(total - 1 - k) * unit : 0;
}

static inline double glide_gain(double from, double to, double back)
{
    return to - (to - from) * back;
}

/* A path's gain at FRAME of the block. Where a loop asks for every frame, let
   GAIN be a copy of its own so one division can serve the whole block. */
static inline struct sound_pair gain_at(const struct path_gain *gain, unsigned frame)
{
    if (gain->done + frame >= gain->total)
        return gain->to;
    double back = glide_back(gain->done + frame, gain->total, 1.0 / gain->total);
    return (struct sound_pair){glide_gain(gain->from.left, gain->to.left, back),
                               glide_gain(gain->from.right, gain->to.right, back)};
}

/* Adds FRAMES frames of IN times GAIN to SUM. CH selects which channel of the
   input each side takes. IN and SUM may not overlap, here and in
   sound_sum_add_sides. */
void sound_sum_add(struct sound_pair *sum, const struct sound_pair *in, unsigned frames,
                   const struct path_gain *gain, enum input_channel ch);

/* Adds IN to SUM once or twice (PASSES, sum_most_passes at most) in one go over
   the samples. Each pass has a gain for the left side and one for the right, and
   each side takes its own channel. */
enum { sum_most_passes = 2 };
void sound_sum_add_sides(struct sound_pair *sum, const struct sound_pair *in, unsigned frames,
                         struct side_gain pass[][2], unsigned passes);

/* Adds the mean of the two sides after their gains to one side of SUM: the
   left one is the center's, the right one the low frequency's (LOW_FREQUENCY).
   Even a mono input buffer can carry different samples on each side, since it
   sums placed voices with gains of their own. */
void sound_sum_add_middle(struct sound_pair *sum, const struct sound_pair *in, unsigned frames,
                          const struct path_gain *gain, int low_frequency);

#endif
