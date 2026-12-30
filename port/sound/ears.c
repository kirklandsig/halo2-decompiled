/* The game's light four-channel processing. One call per pair of
   speakers, with the rear pair facing the other way. Both ears get
   the sound. Its arrival time and tone tell them where it came from.
   See docs/mixing.md for the measurements and the limits of the model. */
#include "routing.h"
#include "lanes.h"

/* Changes from straight ahead, in dB, at intervals of 30 degrees.
   Each row gives the low, middle and high bands at the near ear and
   the far ear, then the extra travel time around the head in samples. */
struct direction {
    int near[3], far[3], delay;
};
static const struct direction measured[] = {
    {{ 0,  0,  0}, {0, 0,  0},  0},
    {{ 0,  2,  3}, {5, 3, -3}, 12},
    {{ 0,  2,  3}, {8, 1, -8}, 22},
    {{-4, -1,  4}, {6, 5, -8}, 30},
    {{-1,  2,  6}, {7, 1, -8}, 22},
    {{ 6,  7,  2}, {5, 3, -4}, 13},
    {{ 5,  5, -3}, {5, 5, -3},  0}
};

static double band(int a, int b, double part)
{
    return pow(10, (a + (b - a) * part) / 20);
}

/* The filter adds six weighted samples. DIRECT weights the current
   sample, EARLY the ones 2 and 4 samples back, MIDDLE the one 6 back
   and LATE the ones 9 and 12 back. */
struct weights { double direct, early, middle, late; };

/* Computes four weights for one ear at fraction PART from row A to B.
   The constants fit the mean power in each band. Equal gains leave only
   the current sample, scaled by that gain. A gain of 1 gives an exact
   copy. The absolute and squared terms let boosts and cuts to the highs
   have different slopes. */
static struct weights shape(const int a[3], const int b[3], double part)
{
    double low = band(a[0], b[0], part), mid = band(a[1], b[1], part), high = band(a[2], b[2], part);
    double bass = low - mid, tilt = mid - high, bend = tilt * tilt;
    return (struct weights){
        .direct = high + 0.41 * tilt - 0.10 * bass - 0.07 * fabs(tilt) - 0.11 * bend,
        .early = (0.93 * tilt + 0.20 * bass - 0.06 * fabs(tilt) - 0.04 * bend) / 2,
        .middle = -0.04 * tilt + 0.21 * bass + 0.14 * fabs(tilt) + 0.06 * bend,
        .late = (-0.29 * tilt + 0.71 * bass + 0.01 * fabs(tilt) + 0.03 * bend) / 2
    };
}

/* Returns each ear's delay and filter weights. ANGLE counts three-degree
   steps from straight ahead, negative to the left. Ten steps separate
   measured rows. Delays are whole samples except during a move. */
static struct ear_settings settings(int angle)
{
    unsigned step = angle < 0 ? -angle : angle;
    const struct direction *a = &measured[step / 10], *b = step == ear_half_turn ? a : a + 1;
    double part = (step % 10) / 10.0;
    int delay = (a->delay * (10 - step % 10) + b->delay * (step % 10) + 5) / 10;
    struct weights near = shape(a->near, b->near, part), far = shape(a->far, b->far, part);
    struct weights left = angle < 0 ? near : far, right = angle < 0 ? far : near;
    return (struct ear_settings){
        .delay = {angle < 0 ? 0 : delay, angle < 0 ? delay : 0},
        .direct = {left.direct, right.direct}, .early = {left.early, right.early},
        .middle = {left.middle, right.middle}, .late = {left.late, right.late}
    };
}

static inline lanes between(struct sound_pair a, struct sound_pair b, double part)
{
    return lanes_from(&a) + (lanes_from(&b) - lanes_from(&a)) * part;
}

/* Where the last frame left the filter if the voice moves again
   before a full block has played. */
static struct ear_settings reached(const struct sound_ears *ears)
{
    struct ear_settings s;
    double part = (double)ears->done / sound_block_frames;
    lanes_to(&s.delay, between(ears->from.delay, ears->to.delay, part));
    lanes_to(&s.direct, between(ears->from.direct, ears->to.direct, part));
    lanes_to(&s.early, between(ears->from.early, ears->to.early, part));
    lanes_to(&s.middle, between(ears->from.middle, ears->to.middle, part));
    lanes_to(&s.late, between(ears->from.late, ears->to.late, part));
    return s;
}

static inline lanes read_pair(const struct sound_pair *in, int left, int right)
{
    return (lanes){in[-left].left, in[-right].right};
}

static inline lanes filtered(const lanes *p, lanes direct, lanes early, lanes middle, lanes late)
{
    return direct * p[0] + early * (p[-2] + p[-4]) + middle * p[-6] + late * (p[-9] + p[-12]);
}

int sound_ear_filter(struct sound_ears *ears, int angle, int starting,
                     const struct sound_pair *in, struct sound_pair *out, unsigned frames)
{
    int moved = !starting && angle != ears->angle;
    if (starting) {
        memset(ears, 0, sizeof(*ears));
        ears->done = sound_block_frames;
    } else if (moved) {
        ears->from = ears->done == sound_block_frames ? ears->to : reached(ears);
        ears->done = 0;
    }
    if (starting || moved) {
        ears->angle = angle;
        ears->to = settings(angle);
    }

    /* Straight ahead is an exact copy. Keep enough history for a move
       in the next block, even though the filter itself has no tail. */
    if (!angle && ears->done == sound_block_frames && frames >= ear_delay) {
        memcpy(out, in, frames * sizeof(*out));
        memcpy(ears->input, in + frames - ear_delay, sizeof(ears->input));
        memcpy(ears->delayed, in + frames - ear_history, sizeof(ears->delayed));
        ears->tail = 0;
        return moved;
    }

    /* Keep the history next to this block so neither loop wraps.
       The extra sample covers the second read at an exact delay of 30. */
    struct sound_pair raw[1 + ear_delay + sound_block_frames];
    raw[0] = (struct sound_pair){0, 0};
    lanes delayed[ear_history + sound_block_frames];
    struct sound_pair *input = raw + 1 + ear_delay;
    lanes *p = delayed + ear_history;
    memcpy(raw + 1, ears->input, sizeof(ears->input));
    memcpy(input, in, frames * sizeof(*input));
    memcpy(delayed, ears->delayed, sizeof(ears->delayed));
    unsigned moving = sound_block_frames - ears->done;
    if (moving > frames)
        moving = frames;
    const struct ear_settings a = ears->from, b = ears->to;
    for (unsigned i = 0; i < moving; ++i) {
        double part = (double)(ears->done + i + 1) / sound_block_frames;
        lanes delay = between(a.delay, b.delay, part);
        int left = (int)delay[0], right = (int)delay[1];
        lanes fraction = delay - (lanes){left, right};
        lanes first = read_pair(input + i, left, right);
        lanes second = read_pair(input + i - 1, left, right);
        p[i] = first + fraction * (second - first);
        lanes_to(&out[i], filtered(p + i, between(a.direct, b.direct, part), between(a.early, b.early, part),
                                   between(a.middle, b.middle, part), between(a.late, b.late, part)));
    }
    ears->done += moving;
    int left = (int)b.delay.left, right = (int)b.delay.right;
#pragma clang loop unroll_count(4)
    for (unsigned i = moving; i < frames; ++i) {
        p[i] = read_pair(input + i, left, right);
        lanes_to(&out[i], filtered(p + i, lanes_from(&b.direct), lanes_from(&b.early),
                                   lanes_from(&b.middle), lanes_from(&b.late)));
    }

    memcpy(ears->input, raw + 1 + frames, sizeof(ears->input));
    memcpy(ears->delayed, delayed + frames, sizeof(ears->delayed));
    ears->tail = 0;
    for (unsigned i = 0; i < ear_delay; ++i)
        if (ears->input[i].left || ears->input[i].right) {
            ears->tail = 1;
            break;
        }
    for (unsigned i = 0; !ears->tail && i < ear_history; ++i)
        ears->tail = ears->delayed[i].left || ears->delayed[i].right;
    return moved;
}
