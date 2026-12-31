/* The game's light four-channel processing. Both ears get the sound.
   Its arrival time and tone tell them where it came from. On six
   speakers routing.c uses the same filtered sound for both pairs.
   See docs/mixing.md for the measurements and the limits of the model. */
#include "routing.h"
#include "lanes.h"

/* Four weights for the groups of taps in filtered. Fitted to the
   measured power in three bands relative to an unplaced sound, including
   the angles between rows (docs/mixing.md). Interpolating the weights
   keeps that fit out of the mixer. The last column is the far ear's
   extra travel time in samples. */
struct weights { double direct, early, middle, late; };
struct direction {
    struct weights near, far;
    int delay;
};
static const struct direction directions[] = {
    /*                  near ear                                      far ear                     delay */
    {{ 0.717220,  0.018135,  0.056768, -0.011093}, { 0.717220,  0.018135,  0.056768, -0.011093},  0},
    {{ 0.901186, -0.004594,  0.000093,  0.003815}, { 0.560450,  0.183995,  0.113428,  0.040265}, 12},
    {{ 1.009460, -0.009030, -0.027690, -0.001643}, { 0.399593,  0.196973,  0.162344,  0.153465}, 22},
    {{ 0.934770, -0.109593, -0.004852,  0.012983}, { 0.247208,  0.217489,  0.230801,  0.013081}, 30},
    {{ 1.193554, -0.094332, -0.012197, -0.002786}, { 0.431971,  0.154008,  0.173901,  0.155663}, 22},
    {{ 0.776671,  0.297316,  0.066734, -0.045707}, { 0.485288,  0.247926,  0.097372,  0.032352}, 13},
    {{ 0.493507,  0.287324,  0.119597, -0.016019}, { 0.493507,  0.287324,  0.119597, -0.016019},  0},
};

static struct weights interpolate(struct weights a, struct weights b, double part)
{
    return (struct weights){
        a.direct + (b.direct - a.direct) * part,
        a.early + (b.early - a.early) * part,
        a.middle + (b.middle - a.middle) * part,
        a.late + (b.late - a.late) * part
    };
}

/* Returns each ear's delay and filter weights. ANGLE counts three-degree
   steps from straight ahead, negative to the left. Ten steps separate
   measured rows. Delays are whole samples except during a move. */
static struct ear_settings settings(int angle)
{
    unsigned step = angle < 0 ? -angle : angle;
    const struct direction *a = &directions[step / 10], *b = step == ear_half_turn ? a : a + 1;
    double part = (step % 10) / 10.0;
    int delay = (a->delay * (10 - step % 10) + b->delay * (step % 10) + 5) / 10;
    struct weights near = interpolate(a->near, b->near, part), far = interpolate(a->far, b->far, part);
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
    return direct * p[0] + early * (p[-1] + p[-2] + p[-3]) +
           middle * (p[-4] + p[-5] + p[-6] + p[-7] + p[-8]) +
           late * (p[-10] + p[-12] + p[-14] + p[-16] + p[-18]);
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
