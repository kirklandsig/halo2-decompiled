/* The game's light four-channel processing. Both ears get the sound.
   Its arrival time and tone tell them where it came from. On six
   speakers routing.c uses the same filtered sound for both pairs.
   See docs/mixing.md for the measurements and the limits of the model. */
#include "routing.h"
#include "lanes.h"

/* One row every 15 degrees from straight ahead to behind. Each row gives
   the far ear's delay at 48 kHz, then the near and far ear weights.
   The weights fit both sets of levels in test_positions.py. Adding a
   direct copy makes the fit sensitive to the timing of the taps. */
static const struct direction {
    int delay;
    double near[ear_groups], far[ear_groups];
} directions[] = {
    { 0, { 0.001754,  0.221436,  0.102518, -0.000147,  0.094344, -0.043513,  0.010517, -0.001576,  0.001916,  0.001881},  /*   0° */
         { 0.001754,  0.221436,  0.102518, -0.000147,  0.094344, -0.043513,  0.010517, -0.001576,  0.001916,  0.001881}},
    { 5, { 0.207175,  0.229478, -0.087439,  0.072087, -0.013629, -0.067578,  0.019951, -0.004507,  0.003009,  0.000984},  /*  15° */
         { 0.037635,  0.045208,  0.156510,  0.019788,  0.011719,  0.069880, -0.022138,  0.010599, -0.001437,  0.003440}},
    {12, { 0.037820,  0.346711,  0.078342,  0.020845,  0.008148, -0.007568,  0.011221, -0.009658,  0.004297, -0.001528},  /*  30° */
         { 0.037751,  0.084659,  0.049886,  0.017669,  0.051445,  0.002798,  0.015302,  0.003794,  0.001150,  0.006658}},
    {18, { 0.028547,  0.341264,  0.126140,  0.022807, -0.043291,  0.058499,  0.016441, -0.015932,  0.003656, -0.001411},  /*  45° */
         { 0.026109,  0.053141,  0.045011,  0.020659,  0.035752,  0.010777,  0.011165,  0.007049,  0.007203,  0.006967}},
    {22, { 0.237148,  0.262738,  0.036360,  0.000889, -0.021422,  0.083653, -0.041229,  0.017417, -0.011831, -0.000235},  /*  60° */
         { 0.011880,  0.033260,  0.022749,  0.027377,  0.038487,  0.013702,  0.008973,  0.011791,  0.016013,  0.002376}},
    {28, { 0.025644,  0.402322,  0.103438, -0.017935, -0.063874,  0.129341, -0.012747,  0.017835, -0.011666, -0.001606},  /*  75° */
         { 0.011870,  0.018630,  0.031853,  0.024815,  0.020282,  0.029297,  0.022369,  0.023596,  0.007718, -0.001397}},
    {30, { 0.357039,  0.219353, -0.143743, -0.005971,  0.047115,  0.129029,  0.007370,  0.000000, -0.007264, -0.001667},  /*  90° */
         { 0.003731,  0.015769,  0.039033,  0.032220,  0.031806,  0.044267,  0.029054,  0.022149, -0.002756, -0.000090}},
    {28, { 0.001879,  0.426284,  0.062066, -0.065178,  0.037463,  0.070516,  0.056540,  0.009183, -0.010940, -0.002831},  /* 105° */
         { 0.015386,  0.015511,  0.038239,  0.026541,  0.010656,  0.024908,  0.024435,  0.023506,  0.006335, -0.000650}},
    {22, { 0.226135,  0.202323, -0.022836, -0.041279,  0.097827,  0.073993,  0.051518, -0.003602, -0.008970, -0.002079},  /* 120° */
         { 0.011877,  0.018353,  0.037258,  0.022274,  0.010304,  0.028171,  0.021661,  0.007421,  0.016004,  0.003368}},
    {17, { 0.144631,  0.151134,  0.064509, -0.021397,  0.059902,  0.078191,  0.054414, -0.008251, -0.002967, -0.004071},  /* 135° */
         { 0.013419,  0.012127,  0.047096,  0.042478,  0.012029,  0.017155,  0.017273,  0.008510,  0.004082,  0.006989}},
    {13, { 0.047278,  0.089666,  0.114096,  0.038289,  0.007679,  0.047473,  0.067657, -0.007345,  0.000911, -0.004608},  /* 150° */
         { 0.031923,  0.034558,  0.065510,  0.041393, -0.000574,  0.025065,  0.020170,  0.006073, -0.002283,  0.005458}},
    { 6, { 0.043066,  0.059742,  0.109092,  0.053602,  0.025140,  0.042327,  0.018597,  0.004491, -0.003985, -0.001256},  /* 165° */
         { 0.008719,  0.018016,  0.058497,  0.069989,  0.026565,  0.021460,  0.017609,  0.008525, -0.002345,  0.001346}},
    { 0, { 0.006391,  0.019269,  0.071722,  0.078979,  0.034007,  0.034901,  0.019116,  0.008622, -0.003517,  0.000000},  /* 180° */
         { 0.006391,  0.019269,  0.071722,  0.078979,  0.034007,  0.034901,  0.019116,  0.008622, -0.003517,  0.000000}},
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
    static const int tap[] = {0, 1, 2, 3, 5, 6, 7, 9, 14, 20, ear_history + 1};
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
