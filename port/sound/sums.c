/* Adds blocks of samples to the mixer's sums, each times a gain that stays or
   glides. Start at add_lanes. These loops take about a sixth of the mixer's time
   (docs/mixing.md, "What the mix costs"), so all but sound_sum_add_middle take a
   frame's two sides at once, in one register of SSE2 or NEON.
   The sums are those of the same steps for one side after the other, bit for
   bit: each side is rounded by itself, and the builds tell the compiler not to
   join a product and a sum. A side with no gain gets zeros added. That leaves
   its sum as it is, for the sums start at positive zero and never come to a
   negative one. */
#include "sums.h"

#define SUMS_INLINE static inline __attribute__((always_inline))

/* a left and a right number in one register, and in memory, where a pair lies as doubles do and not always on 16 bytes */
typedef double lanes __attribute__((vector_size(16)));
typedef double lanes_in_memory __attribute__((vector_size(16), aligned(4), may_alias));

SUMS_INLINE lanes lanes_from(const struct sound_pair *pair)
{
    return *(const lanes_in_memory *)pair;
}

SUMS_INLINE void lanes_to(struct sound_pair *pair, lanes value)
{
    *(lanes_in_memory *)pair = value;
}

/* One pass's gain for both sides. TO_GO counts the frames until each side
   arrives, WAY is the whole of its glide and UNIT one frame's share of it.
   A side that does not glide has a WAY of zero. */
struct lane_gain { lanes to, way, to_go, unit; };

static struct lane_gain lane_gain_of(const struct side_gain side[2])
{
    struct lane_gain gain;
    for (unsigned i = 0; i < 2; ++i) {
        int glides = side[i].done < side[i].total;
        gain.to[i] = side[i].to;
        gain.way[i] = glides ? side[i].to - side[i].from : 0;
        gain.to_go[i] = glides ? (double)(side[i].total - 1 - side[i].done) : 0;
        gain.unit[i] = glides ? 1.0 / side[i].total : 0;
    }
    return gain;
}

/* Returns the gain at this frame, as glide_back and glide_gain give it for each
   side, and moves GAIN on to the next frame. TO_GO goes on below zero behind the
   glide's end, where it counts as zero. */
SUMS_INLINE lanes gliding_gain(struct lane_gain *gain)
{
    typedef long long bits __attribute__((vector_size(16)));
    bits on_the_way = gain->to_go > (lanes){0, 0}; /* all bits of a side set, or none */
    lanes back = (lanes)((bits)gain->to_go & on_the_way) * gain->unit;
    gain->to_go -= (lanes){1, 1};
    return gain->to - gain->way * back;
}

/* Adds IN to SUM once for each pass, times that pass's gain. All sums but
   sound_sum_add_middle's go through this loop. The callers give PASSES, GLIDES
   and CH as constants, so that each gets a loop without their tests.
   GLIDES may be 1 for a gain that stays: its WAY is zero, so the result is the
   same. With 0 every gain is its TO from the first frame on. */
SUMS_INLINE void add_lanes(struct sound_pair *restrict sum, const struct sound_pair *restrict in, unsigned frames,
                           struct side_gain pass[][2], unsigned passes, int glides, enum output_side ch)
{
    struct lane_gain first = lane_gain_of(pass[0]), second = first;
    if (passes > 1)
        second = lane_gain_of(pass[1]);
    /* (a phone's small processors run in order: with four frames side by side one's steps fill the waits of another's) */
#pragma clang loop unroll_count(4)
    for (unsigned i = 0; i < frames; ++i) {
        lanes input = lanes_from(&in[i]), total = lanes_from(&sum[i]);
        if (ch != both_ears)
            input = ch == left_channel ? (lanes){in[i].left, in[i].left} : (lanes){in[i].right, in[i].right};
        total += (glides ? gliding_gain(&first) : first.to) * input;
        if (passes > 1)
            total += (glides ? gliding_gain(&second) : second.to) * input;
        lanes_to(&sum[i], total);
    }
}

static int side_glides(const struct side_gain *side)
{
    return side->done < side->total && side->from != side->to;
}

void sound_sum_add_sides(struct sound_pair *sum, const struct sound_pair *in, unsigned frames,
                         struct side_gain pass[][2], unsigned passes)
{
    int glides = 0;
    for (unsigned i = 0; i < passes; ++i)
        glides |= side_glides(&pass[i][0]) || side_glides(&pass[i][1]);
    if (passes == 1 && glides)
        add_lanes(sum, in, frames, pass, 1, 1, both_ears);
    else if (passes == 1)
        add_lanes(sum, in, frames, pass, 1, 0, both_ears);
    else if (glides)
        add_lanes(sum, in, frames, pass, 2, 1, both_ears);
    else
        add_lanes(sum, in, frames, pass, 2, 0, both_ears);
}

void sound_sum_add(struct sound_pair *sum, const struct sound_pair *in, unsigned frames,
                   const struct path_gain *gain, enum output_side ch)
{
    struct side_gain pass[1][2] = {{{gain->from.left, gain->to.left, gain->done, gain->total},
                                    {gain->from.right, gain->to.right, gain->done, gain->total}}};
    int glides = gain->done < gain->total;
    if (!glides && gain->to.left == 0 && gain->to.right == 0)
        return;
    if (ch == both_ears)
        sound_sum_add_sides(sum, in, frames, pass, 1);
    else if (ch == left_channel)
        add_lanes(sum, in, frames, pass, 1, 1, left_channel);
    else
        add_lanes(sum, in, frames, pass, 1, 1, right_channel);
}

void sound_sum_add_middle(struct sound_pair *sum, const struct sound_pair *in, unsigned frames,
                          const struct path_gain *gain, int low_frequency)
{
    double unit = gain->done < gain->total ? 1.0 / gain->total : 0;
    for (unsigned i = 0; i < frames; ++i) {
        struct sound_pair scale = gain->to;
        unsigned frame = gain->done + i;
        if (frame < gain->total) {
            double back = glide_back(frame, gain->total, unit);
            scale.left = glide_gain(gain->from.left, scale.left, back);
            scale.right = glide_gain(gain->from.right, scale.right, back);
        }
        double mean = (in[i].left * scale.left + in[i].right * scale.right) * 0.5;
        if (low_frequency)
            sum[i].right += mean;
        else
            sum[i].left += mean;
    }
}
