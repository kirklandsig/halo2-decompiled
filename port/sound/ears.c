/* The game's light four-channel processing. Both ears get the sound.
   Its arrival time and tone tell them where it came from. On six
   speakers routing.c uses the same filtered sound for both pairs.
   See docs/mixing.md for the measurements and the limits of the model. */
#include "routing.h"
#include "lanes.h"

/* One row every 15 degrees from straight ahead to behind. Each row gives
   the far ear's delay at 48 kHz, then the near and far ear weights. */
static const struct direction {
    int delay;
    double near[ear_groups], far[ear_groups];
} directions[] = {
    { 0, { 0.051547,  0.432294,  0.206629, -0.127472,  0.260604, -0.174518,  0.085514, -0.021809,  0.015285,  0.015547},  /*   0° */
         { 0.051547,  0.432294,  0.206629, -0.127472,  0.260604, -0.174518,  0.085514, -0.021809,  0.015285,  0.015547}},
    { 4, { 0.099479,  0.361043,  0.392722, -0.349842,  0.269954, -0.245787,  0.054642,  0.012457, -0.008348,  0.014961},  /*  15° */
         { 0.254476,  0.289767,  0.070838,  0.013886,  0.345233, -0.016033, -0.005568,  0.057783, -0.010128,  0.031176}},
    {11, { 0.076120,  0.509115,  0.371738, -0.173110,  0.175549, -0.228884,  0.072028,  0.005786, -0.005548, -0.007335},  /*  30° */
         { 0.209927,  0.218285,  0.125752,  0.103130,  0.316054,  0.032302,  0.046786,  0.050893, -0.009631,  0.059676}},
    {18, { 0.211396,  0.318722,  0.506714, -0.161293,  0.262986, -0.217157,  0.111213, -0.114993,  0.010797, -0.011383},  /*  45° */
         { 0.137018,  0.232348,  0.199153,  0.120643,  0.200932,  0.123820,  0.022659,  0.084113,  0.037499,  0.070626}},
    {24, { 0.494750,  0.132575,  0.495296, -0.340843,  0.230470, -0.277942,  0.139734, -0.086306, -0.004198, -0.015318},  /*  60° */
         { 0.109372,  0.188716,  0.192568,  0.155561,  0.171436,  0.139275,  0.075622,  0.124730,  0.093685,  0.011761}},
    {29, { 0.516886, -0.042687,  0.452790, -0.345419,  0.180322, -0.214772,  0.268653, -0.097289, -0.015656, -0.020467},  /*  75° */
         { 0.061219,  0.138414,  0.172427,  0.182773,  0.175986,  0.169073,  0.170781,  0.113024,  0.037507, -0.002607}},
    {30, { 0.319980, -0.121540,  0.367007, -0.269186,  0.213616, -0.323584,  0.295223, -0.107389, -0.015703, -0.034210},  /*  90° */
         { 0.050094,  0.193020,  0.241190,  0.210532,  0.169588,  0.204177,  0.152800,  0.074283,  0.000743, -0.009000}},
    {28, { 0.308303,  0.133489,  0.232134, -0.311085,  0.216003, -0.249229,  0.335250, -0.121314, -0.021380, -0.033515},  /* 105° */
         { 0.076895,  0.159819,  0.202177,  0.187920,  0.161964,  0.167138,  0.155412,  0.115814,  0.042336, -0.011993}},
    {23, { 0.282137,  0.254851,  0.063975, -0.083614,  0.130357, -0.233876,  0.389925, -0.137246, -0.014181, -0.032349},  /* 120° */
         { 0.077882,  0.163377,  0.215878,  0.177094,  0.131964,  0.144360,  0.069503,  0.126104,  0.100731,  0.014762}},
    {18, { 0.295967,  0.350404,  0.153067,  0.011188,  0.056341, -0.127277,  0.377986, -0.014122, -0.079869, -0.019285},  /* 135° */
         { 0.124753,  0.189272,  0.265629,  0.185741,  0.149636,  0.118774,  0.039746,  0.077148,  0.021671,  0.066430}},
    {13, { 0.014143,  0.231136,  0.253385,  0.413710,  0.228272,  0.030402,  0.263501, -0.014884, -0.073113, -0.004313},  /* 150° */
         { 0.189731,  0.232384,  0.288650,  0.181951,  0.154818,  0.125799,  0.056779,  0.058280, -0.015999,  0.032727}},
    { 6, { 0.019404,  0.188406,  0.234151,  0.375337,  0.243627,  0.099029,  0.164256,  0.015689, -0.028091, -0.007965},  /* 165° */
         { 0.169647,  0.244682,  0.306396,  0.236721,  0.164467,  0.129999,  0.034333,  0.068283, -0.024035,  0.007811}},
    { 0, {-0.003047,  0.181608,  0.232878,  0.360819,  0.227015,  0.113289,  0.127582,  0.026099, -0.011584, -0.006349},  /* 180° */
         {-0.003047,  0.181608,  0.232878,  0.360819,  0.227015,  0.113289,  0.127582,  0.026099, -0.011584, -0.006349}},
};

/* ANGLE counts three-degree steps, negative to the left. Interpolate
   between measured rows and round the far ear's delay to a whole frame. */
static struct ear_settings settings(int angle)
{
    enum { steps_per_row = 5 };
    int step = angle < 0 ? -angle : angle;
    const struct direction *a = &directions[step / steps_per_row], *b = step == ear_half_turn ? a : a + 1;
    double part = (double)(step % steps_per_row) / steps_per_row;
    int delay = (int)(a->delay + (b->delay - a->delay) * part + 0.5);
    struct ear_settings s = {.delay = {angle < 0 ? 0 : delay, angle < 0 ? delay : 0}};
    for (unsigned i = 0; i < ear_groups; ++i) {
        double near = a->near[i] + (b->near[i] - a->near[i]) * part;
        double far = a->far[i] + (b->far[i] - a->far[i]) * part;
        s.weight[i] = angle < 0 ? (struct sound_pair){near, far} : (struct sound_pair){far, near};
    }

    /* A group takes the difference of two running totals. At their
       shared boundary two groups use the same total with opposite
       signs. Combine their weights once, including zero past the end. */
    for (int i = ear_groups; i > 0; --i)
        lanes_to(&s.weight[i], lanes_from(&s.weight[i]) - lanes_from(&s.weight[i - 1]));
    return s;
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
    for (unsigned i = 0; i <= ear_groups; ++i)
        lanes_to(&s.weight[i], between(ears->from.weight[i], ears->to.weight[i], part));
    return s;
}

static inline lanes read_pair(const struct sound_pair *in, int left, int right)
{
    return (lanes){in[-left].left, in[-right].right};
}

/* Tap boundaries count back from the sample due. Add alternate
   boundaries separately so the processor can work on both sums at once. */
static inline lanes filtered(const lanes *sum, const struct ear_settings *a, const struct ear_settings *b, double part)
{
    static const int tap[] = {0, 1, 2, 3, 4, 6, 8, 11, 15, 21, ear_history + 1};
    lanes result[2] = {0};
#pragma clang loop unroll(full)
    for (unsigned i = 0; i <= ear_groups; ++i) {
        lanes weight = a ? between(a->weight[i], b->weight[i], part) : lanes_from(&b->weight[i]);
        result[i % 2] += weight * sum[-tap[i]];
    }
    return result[0] + result[1];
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
    lanes delayed[ear_history + sound_block_frames], totals[1 + ear_history + sound_block_frames];
    struct sound_pair *input = raw + 1 + ear_delay;
    lanes *p = delayed + ear_history;
    lanes *sum = totals + ear_history;
    memcpy(raw + 1, ears->input, sizeof(ears->input));
    memcpy(input, in, frames * sizeof(*input));
    memcpy(delayed, ears->delayed, sizeof(ears->delayed));

    /* Start the running totals afresh each block so rounding errors
       cannot build up. Keep the samples themselves for the next call. */
    totals[0] = (lanes){0, 0};
    for (unsigned i = 0; i < ear_history; ++i)
        totals[i + 1] = totals[i] + delayed[i];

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
        sum[i + 1] = sum[i] + p[i];
        lanes_to(&out[i], filtered(sum + i + 1, &a, &b, part));
    }
    ears->done += moving;
    int left = (int)b.delay.left, right = (int)b.delay.right;
#pragma clang loop unroll_count(4)
    for (unsigned i = moving; i < frames; ++i) {
        p[i] = read_pair(input + i, left, right);
        sum[i + 1] = sum[i] + p[i];
        lanes_to(&out[i], filtered(sum + i + 1, NULL, &b, 0));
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
