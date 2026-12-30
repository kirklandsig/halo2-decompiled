/* port: encodes and decodes speech and applies the voice mask (voice_codec.h).
   A frame holds 20 ms of speech at 8,000 samples a second in 72 bits.
   The only host calls are the C library's math and memory operations.

   Start with port_voice_encode for the search that picks the predictor,
   pitch and shape. port_voice_decode reads those choices and makes the
   sound one half frame at a time. port_voice_mask_block works on speech
   samples before encoding. It changes the harmonics' levels and
   adds breath under the same spectral envelope.

   The codec is a linear-prediction coder with analysis by synthesis, the
   textbook kind. Each frame carries a short-term predictor (the shape of the
   mouth) and, for each half of the frame, an excitation (the sound of the
   throat) made of two parts: the excitation one pitch period ago, and one of a
   fixed set of noise-like shapes. In the names below a shape is always one of
   these, never the mouth's. The encoder picks both by making the far
   end's sound for each choice and seeking a close fit to the speech, with the
   error weighted so that it hides under the loud parts of the spectrum.

   The 72 bits of a frame, in their order:
     30  the predictor: ten reflection coefficients, each as an angle (its
         arc sine) counted from part of the last frame's
         the first half:
      7  its pitch period, 20 to 147 samples
      3  its share of the excitation a period ago
      5  its shape's gain, in steps of 2.4 decibels
      8  its shape, 1 of 128, and the shape's sign
         the second half:
      4  its pitch period, 8 less to 7 more than the first's
      3  its share of the excitation a period ago
      4  its shape's gain, 8 steps less to 7 more than the first's
      8  its shape and the shape's sign
   The decoder accepts any nine bytes, even in a damaged frame.
   A malicious sequence can repeatedly add more than the whole excitation
   of a period ago. The excitation could grow until no number holds it
   and leave the decoder silent for good. If sound_of finds excessive
   energy or a NaN, make_half resets the decoder and writes silence
   for that half frame.

   The steps, the ranges and the shapes are the port's own, set by measuring:
   what another codec made does not decode. */

#ifdef PORT_ONLINE_NATIVE

#include <math.h>
#include <string.h>

#include "voice_codec.h"

#define ORDER PORT_VOICE_CODEC_ORDER
#define PART PORT_VOICE_CODEC_PART
#define SAMPLES PORT_VOICE_CODEC_SAMPLES
#define LAG_MAX PORT_VOICE_CODEC_LAG_MAX
#define LAG_MIN 20
#define SHAPES 128
#define SHAPE_PULSES 5

/* The second half of a frame stores its lag and its shape gain's index as changes from the first half's. CHANGE_BIAS is
   added to a change, which can be negative, so that it fits a field without a sign. */
enum
{
	LAG_BITS = 7,
	PITCH_GAIN_BITS = 3,
	PITCH_GAINS = 1 << PITCH_GAIN_BITS,
	SHAPE_AND_SIGN_BITS = 8,
	SHAPE_GAIN_BITS = 5,
	SHAPE_GAIN_MAX = (1 << SHAPE_GAIN_BITS) - 1,
	CHANGE_BITS = 4,
	CHANGE_BIAS = 1 << (CHANGE_BITS - 1),
	CHANGE_MAX = CHANGE_BIAS - 1
};

/* ---- the predictor's code ---- */

/* each reflection coefficient's angle: its bits, its usual value and the
   step, all measured over speech (angles in radians) */
static const int angle_bits[ORDER] = { 5, 5, 4, 3, 3, 2, 2, 2, 2, 2 };
static const float angle_mean[ORDER] = { -0.85f, 0.60f, -0.10f, 0.28f, 0.0f, 0.05f, -0.08f, 0.05f, 0.05f, 0.10f };
static const float angle_step[ORDER] = { 0.065f, 0.060f, 0.09f, 0.14f, 0.13f, 0.18f, 0.17f, 0.16f, 0.16f, 0.13f };
/* how much of the last frame's distance from the usual value is expected again */
static const float angle_carry = 0.4f;
/* the largest angle, just short of a right angle, so that its sine, the
   coefficient, stays below 1 */
static const float angle_most = 1.5f;

static const float pitch_gains[PITCH_GAINS] = { 0.0f, 0.2f, 0.4f, 0.55f, 0.7f, 0.82f, 0.94f, 1.08f };

/* shape gains: 2.4 decibels a step from 3 */
static float shape_gain_of(int index)
{
	return 3.0f * expf(0.27631021f * (float)index);
}

/* ---- bits ---- */

static void put_bits(unsigned char *frame, int *at, unsigned int value, int count)
{
	while (count-- > 0)
	{
		if (value >> count & 1)
			frame[*at >> 3] |= (unsigned char)(0x80 >> (*at & 7));
		(*at)++;
	}
}

static unsigned int get_bits(const unsigned char *frame, int *at, int count)
{
	unsigned int value = 0;
	while (count-- > 0)
	{
		value = value << 1 | (frame[*at >> 3] >> (7 - (*at & 7)) & 1u);
		(*at)++;
	}
	return value;
}

/* ---- the shapes: SHAPE_PULSES pulses each, from a fixed random sequence ---- */

struct shape
{
	unsigned char place[SHAPE_PULSES];
	signed char sign[SHAPE_PULSES];
};

static unsigned int next_random(unsigned int *state)
{
	*state = *state * 1664525u + 1013904223u;
	return *state >> 16;
}

/* the shape of an index: the same on every copy. It is short, so it is made
   each time, and nothing has to be set up or shared between threads */
static void make_shape(int index, struct shape *shape)
{
	unsigned int state = 0x2545f491u + (unsigned int)index * 2654435761u;
	int i;
	next_random(&state);
	next_random(&state);
	for (i = 0; i < SHAPE_PULSES; i++)
	{
		/* one pulse in each stretch of PART / SHAPE_PULSES samples, so a
		   shape is noise all along the half */
		shape->place[i] = (unsigned char)(i * PART / SHAPE_PULSES + (int)(next_random(&state) % (PART / SHAPE_PULSES)));
		shape->sign[i] = next_random(&state) & 1 ? 1 : -1;
	}
}

/* Builds a half frame of samples from the shape's pulses. Their energy
   totals about 1 before any repeats. If the pitch period is shorter than
   the half frame, the function repeats the pulses every period until the
   half frame ends. Each repeat scales the previous one. */
static void shape_samples(int index, int lag, float pitch_gain, float *out)
{
	static const float scale = 0.4472136f;   /* 1 over the root of SHAPE_PULSES */
	struct shape shape;
	float again = pitch_gain > 0.8f ? 0.8f : pitch_gain;
	int i;
	make_shape(index, &shape);
	for (i = 0; i < PART; i++)
		out[i] = 0.0f;
	for (i = 0; i < SHAPE_PULSES; i++)
		out[shape.place[i]] += scale * (float)shape.sign[i];
	for (i = lag; i < PART; i++)
		out[i] += again * out[i - lag];
}

/* ---- filters ---- */

/* Extends the predictor by one reflection coefficient k, using the previous
   coefficients in reverse order before any of them change. */
static inline __attribute__((always_inline)) void add_reflection(float *a, int order, float k)
{
	float before[ORDER];
	int j;
	memcpy(before, a, sizeof(float) * (size_t)order);
	for (j = 0; j < order; j++)
		a[j] = before[j] + k * before[order - 1 - j];
	a[order] = k;
}

/* the predictor of a set of angles: 1 + a[0] z^-1 + ... */
static void predictor_of(const float *angles, float *a)
{
	int i;
	for (i = 0; i < ORDER; i++)
		add_reflection(a, i, sinf(angles[i]));
}

/* Makes the peaks of a predictor's filter broader and lower. The coefficients
   are multiplied by by, by its square and so on. by lies between 0 and 1: near 1
   little changes, near 0 the filter is almost flat. */
static void widen(const float *a, float by, float *out)
{
	float power = by;
	int i;
	for (i = 0; i < ORDER; i++, power *= by)
		out[i] = a[i] * power;
}

/* Rebuilds a signal from its prediction errors (y = x / A).
   Each prediction uses earlier outputs. memory holds the last ORDER
   outputs, newest first. */
static void all_pole(const float *a, const float *in, float *out, int count, float *memory)
{
	int i, j;
	for (i = 0; i < count; i++)
	{
		float value = in[i];
		for (j = 0; j < ORDER; j++)
			value -= a[j] * memory[j];
		for (j = ORDER - 1; j > 0; j--)
			memory[j] = memory[j - 1];
		memory[0] = value;
		out[i] = value;
	}
}

/* Removes the predicted part of a signal to get its errors (y = A x).
   Each prediction uses earlier inputs. memory holds the last ORDER
   inputs, newest first. */
static void all_zero(const float *a, const float *in, float *out, int count, float *memory)
{
	int i, j;
	for (i = 0; i < count; i++)
	{
		float value = in[i], x = in[i];
		for (j = 0; j < ORDER; j++)
			value += a[j] * memory[j];
		for (j = ORDER - 1; j > 0; j--)
			memory[j] = memory[j - 1];
		memory[0] = x;
		out[i] = value;
	}
}

/* the value clipped to a sample's range, with the fraction dropped */
static short sample_of(float value)
{
	return (short)(value > 32767.0f ? 32767.0f : value < -32768.0f ? -32768.0f : value);
}

static float dot(const float *a, const float *b, int count)
{
	float sum = 0.0f;
	int i;
	for (i = 0; i < count; i++)
		sum += a[i] * b[i];
	return sum;
}

/* the excitation a period ago; a period shorter than the half repeats.
   history ends at the half's start */
static void pitch_part(const float *history, int lag, float *out)
{
	int i;
	for (i = 0; i < PART; i++)
		out[i] = i < lag ? history[LAG_MAX + 1 - lag + i] : out[i - lag];
}

/* Mixes one half frame and saves it for the next pitch period on both ends. */
static inline __attribute__((always_inline)) void mix_excitation(float *history, float *excitation,
	const float *pitch, float pitch_gain, const float *shape, float shape_gain)
{
	int i;
	for (i = 0; i < PART; i++)
		excitation[i] = pitch_gain * pitch[i] + shape_gain * shape[i];
	memmove(history, history + PART, sizeof(float) * (LAG_MAX + 1 - PART));
	memcpy(history + LAG_MAX + 1 - PART, excitation, sizeof(float) * PART);
}

/* ---- the encoder ---- */

void port_voice_encoder_start(struct port_voice_encoder *encoder)
{
	memset(encoder, 0, sizeof(*encoder));
	memcpy(encoder->angles, angle_mean, sizeof(angle_mean));
}

/* Finds the predictor's angles from one frame and the half before it.
   The window gives the most weight to samples near the middle of the
   current frame. r[i] measures how closely the windowed speech matches
   itself shifted by i samples. Each pass uses those correlations and
   the remaining prediction error to add one reflection coefficient.
   Its arc sine gives the next angle. */
static void analyze(const float *speech, float *angles)
{
	enum { WINDOW = PART + SAMPLES };
	float windowed[WINDOW], r[ORDER + 1], a[ORDER], error;
	int i, j;
	for (i = 0; i < WINDOW; i++)
	{
		/* rises over two thirds, falls over the last third */
		const int top = WINDOW * 2 / 3;
		float w = i < top ? 0.54f - 0.46f * cosf(3.14159265f * ((float)i + 0.5f) / (float)top)
			: 0.54f + 0.46f * cosf(3.14159265f * ((float)(i - top) + 0.5f) / (float)(WINDOW - top));
		windowed[i] = speech[i] * w;
	}
	for (i = 0; i <= ORDER; i++)
	{
		/* a 60 Hz widening, so no peak is sharper than the code can hold */
		float turn = 2.0f * 3.14159265f * 60.0f * (float)i / (float)PORT_VOICE_CODEC_RATE;
		r[i] = dot(windowed + i, windowed, WINDOW - i) * expf(-0.5f * turn * turn);
	}
	/* a touch more energy than there is: silence would divide by zero below */
	r[0] = r[0] * 1.0003f + 1.0f;
	error = r[0];
	for (i = 0; i < ORDER; i++)
	{
		float k = r[i + 1];
		for (j = 0; j < i; j++)
			k += a[j] * r[i - j];
		k = -k / error;
		if (k > 0.998f)
			k = 0.998f;
		if (k < -0.998f)
			k = -0.998f;
		add_reflection(a, i, k);
		error *= 1.0f - k * k;
		angles[i] = asinf(k);
	}
}

/* what the next angle is counted from */
static float expected_angle(const float *last, int i)
{
	return angle_mean[i] + angle_carry * (last[i] - angle_mean[i]);
}

static float angle_from_index(const float *last, int i, int index)
{
	float value = expected_angle(last, i) + angle_step[i] * ((float)index - 0.5f * (float)((1 << angle_bits[i]) - 1));
	return value > angle_most ? angle_most : value < -angle_most ? -angle_most : value;
}

/* Both ends use the midpoint of successive coded angles for the first half frame. */
static inline __attribute__((always_inline)) float first_half_angle(float previous, float current)
{
	return 0.5f * (previous + current);
}

static int within(int value, int least, int most)
{
	return value < least ? least : value > most ? most : value;
}

static int index_from_angle(const float *last, int i, float value)
{
	int most = (1 << angle_bits[i]) - 1;
	int index = (int)floorf((value - expected_angle(last, i)) / angle_step[i] + 0.5f * (float)most + 0.5f);
	return within(index, 0, most);
}

/* what the encoder works on for half a frame */
struct half_frame
{
	float a[ORDER];                                  /* its predictor, */
	float near_peaks[ORDER], far_peaks[ORDER];       /* and that widened a little and a lot: the two filters that weigh an error */
	float residual[PART];                            /* the speech without what the predictor tells of it */
	float target[PART];                              /* the sound the excitation has to make, weighted */
	float one_heard[PART];                           /* weighted response to a single unit pulse */
	int lag, pitch_index;                            /* the pitch period and the index of the pitch gain */
	float pitch[PART], pitch_heard[PART];            /* that sound, and how it is heard */
	float target_pitch, pitch_energy;                /* dot products for the chosen pitch, with 1 added to the energy */
	int shape_index, sign, gain_index;
	float shape[PART], shape_heard[PART];
};

/* the next frame's samples without their slowest part, into speech after
   the last half frame of the one before. high_pass: the last sample as it
   came and as it went */
static void take_speech(float *speech, float *high_pass, const short *samples)
{
	int i;
	memmove(speech, speech + SAMPLES, sizeof(float) * PART);
	for (i = 0; i < SAMPLES; i++)
	{
		float x = (float)samples[i];
		float y = x - high_pass[0] + 0.95f * high_pass[1];
		high_pass[0] = x;
		high_pass[1] = y;
		speech[PART + i] = y;
	}
}

/* Sets the half's predictor, filters, residual, target and one_heard, from its speech
   and angles. The ORDER samples in front of speech are read too. */
static void set_target(const struct port_voice_encoder *encoder, const float *speech, const float *angles, struct half_frame *half)
{
	float memory[ORDER];
	int i;
	predictor_of(angles, half->a);
	widen(half->a, 0.92f, half->near_peaks);
	widen(half->a, 0.6f, half->far_peaks);

	/* the speech less what the far end's filter still rings with, weighted */
	for (i = 0; i < ORDER; i++)
		memory[i] = speech[-1 - i];
	all_zero(half->a, speech, half->residual, PART, memory);
	memcpy(memory, encoder->error, sizeof(memory));
	all_pole(half->a, half->residual, half->target, PART, memory);
	memcpy(memory, encoder->error, sizeof(memory));
	all_zero(half->near_peaks, half->target, half->target, PART, memory);
	memcpy(memory, encoder->weighted, sizeof(memory));
	all_pole(half->far_peaks, half->target, half->target, PART, memory);

	memset(half->one_heard, 0, sizeof(half->one_heard));
	half->one_heard[0] = 1.0f;
	for (i = 0; i < ORDER; i++)
		half->one_heard[i + 1] = half->near_peaks[i];
	memset(memory, 0, sizeof(memory));
	all_pole(half->a, half->one_heard, half->one_heard, PART, memory);
	memset(memory, 0, sizeof(memory));
	all_pole(half->far_peaks, half->one_heard, half->one_heard, PART, memory);
}

/* how an excitation is heard: the sum of what each of its samples makes */
static void hear(const struct half_frame *half, const float *excitation, float *heard)
{
	int i, j;
	memset(heard, 0, sizeof(float) * PART);
	for (j = 0; j < PART; j++)
	{
		if (excitation[j] == 0.0f)
			continue;
		for (i = j; i < PART; i++)
			heard[i] += excitation[j] * half->one_heard[i - j];
	}
}

/* a pitch period between low and high whose sound a period ago fits the
   target, favoring shorter periods, and the share of it that would be right alone */
static void choose_pitch(const struct port_voice_encoder *encoder, struct half_frame *half, int low, int high)
{
	float heard[PART], best = -1.0f;
	int lag, i;
	if (low < LAG_MIN)
		low = LAG_MIN;
	if (high > LAG_MAX)
		high = LAG_MAX;
	half->lag = low;
	half->target_pitch = 0.0f;
	half->pitch_energy = 1.0f;
	memset(half->pitch_heard, 0, sizeof(half->pitch_heard));
	for (lag = low; lag <= high; lag++)
	{
		float target_pitch, pitch_energy, score;
		if (lag > low && lag > PART)
		{
			/* one sample more of history in front of the last lag's */
			float front = encoder->excitation[LAG_MAX + 1 - lag];
			for (i = PART - 1; i > 0; i--)
				heard[i] = heard[i - 1] + front * half->one_heard[i];
			heard[0] = front * half->one_heard[0];
		}
		else
		{
			pitch_part(encoder->excitation, lag, half->pitch);
			hear(half, half->pitch, heard);
		}
		target_pitch = dot(half->target, heard, PART);
		pitch_energy = dot(heard, heard, PART) + 1.0f;
		score = target_pitch > 0.0f ? target_pitch * target_pitch / pitch_energy : 0.0f;
		if (score > best * 1.04f)
		{
			best = score;
			half->lag = lag;
			half->target_pitch = target_pitch;
			half->pitch_energy = pitch_energy;
			memcpy(half->pitch_heard, heard, sizeof(half->pitch_heard));
		}
	}
	pitch_part(encoder->excitation, half->lag, half->pitch);

	half->pitch_index = 0;
	for (i = 1; i < PITCH_GAINS; i++)
	{
		if (half->target_pitch > 0.5f * (pitch_gains[i] + pitch_gains[i - 1]) * half->pitch_energy)
			half->pitch_index = i;
	}
}

/* Chooses the shape and sign that best fit the target alongside the pitch.
   When the pitch gain is nonzero, the score allows for a change in that
   gain. The search leaves the gain itself unchanged. */
static void choose_shape(struct half_frame *half)
{
	float shape[PART], heard[PART], best = -1.0f;
	int index;
	half->shape_index = half->sign = 0;
	memset(half->shape, 0, sizeof(half->shape));
	memset(half->shape_heard, 0, sizeof(half->shape_heard));
	for (index = 0; index < SHAPES; index++)
	{
		float target_shape, energy, pitch_shape, score;
		shape_samples(index, half->lag, pitch_gains[half->pitch_index], shape);
		hear(half, shape, heard);
		target_shape = dot(half->target, heard, PART);
		pitch_shape = dot(half->pitch_heard, heard, PART);
		energy = dot(heard, heard, PART) + 1.0e-3f;
		if (half->pitch_index)
		{
			target_shape -= pitch_shape * half->target_pitch / half->pitch_energy;
			energy -= pitch_shape * pitch_shape / half->pitch_energy;
			if (energy < 1.0e-3f)
				energy = 1.0e-3f;
		}
		score = target_shape * target_shape / energy;
		if (score > best)
		{
			best = score;
			half->shape_index = index;
			half->sign = target_shape < 0.0f;
			memcpy(half->shape, shape, sizeof(half->shape));
			memcpy(half->shape_heard, heard, sizeof(half->shape_heard));
		}
	}
}

/* the shape's gain beside the pitch part's, between low and high. The shape
   uses the pitch gain capped at 0.8 for its repeats. The pitch gain itself
   stays unchanged. */
static void choose_gain(struct half_frame *half, int low, int high)
{
	float target_shape = dot(half->target, half->shape_heard, PART) * (half->sign ? -1.0f : 1.0f);
	float pitch_shape = dot(half->pitch_heard, half->shape_heard, PART) * (half->sign ? -1.0f : 1.0f);
	float energy = dot(half->shape_heard, half->shape_heard, PART), best = 0.0f;
	int i;
	if (low < 0)
		low = 0;
	half->gain_index = low;
	for (i = low; i <= high && i <= SHAPE_GAIN_MAX; i++)
	{
		float gain = shape_gain_of(i);
		float distance = gain * gain * energy - 2.0f * gain * (target_shape - pitch_gains[half->pitch_index] * pitch_shape);
		if (i == low || distance < best)
		{
			best = distance;
			half->gain_index = i;
		}
	}
}

/* Brings the encoder's memory to the end of this half: the excitation, which the
   far end will have too, and the last errors that the far end's sound leaves,
   plain and weighted. */
static void follow_far_end(struct port_voice_encoder *encoder, const struct half_frame *half)
{
	float pitch = pitch_gains[half->pitch_index], gain = shape_gain_of(half->gain_index) * (half->sign ? -1.0f : 1.0f);
	float excitation[PART], made[PART], memory[ORDER];
	int i;
	mix_excitation(encoder->excitation, excitation, half->pitch, pitch, half->shape, gain);
	/* the error's own filter: the residual less the excitation */
	for (i = 0; i < PART; i++)
		made[i] = half->residual[i] - excitation[i];
	memcpy(memory, encoder->error, sizeof(memory));
	all_pole(half->a, made, made, PART, encoder->error);
	all_zero(half->near_peaks, made, made, PART, memory);
	all_pole(half->far_peaks, made, made, PART, encoder->weighted);
}

struct search_bounds
{
	int lag_low, lag_high;
	int gain_low, gain_high;
};

/* Chooses a half frame's pitch, shape and gain, then updates the encoder with what the decoder will hear. */
static inline __attribute__((always_inline)) void search_half(struct port_voice_encoder *encoder, struct half_frame *half,
	const float *speech, const float *angles, struct search_bounds bounds)
{
	set_target(encoder, speech, angles, half);
	choose_pitch(encoder, half, bounds.lag_low, bounds.lag_high);
	choose_shape(half);
	choose_gain(half, bounds.gain_low, bounds.gain_high);
	follow_far_end(encoder, half);
}

void port_voice_encode(struct port_voice_encoder *encoder, const short *samples, unsigned char *frame)
{
	struct half_frame halves[2], *first = &halves[0], *second = &halves[1];
	float measured_angles[ORDER], coded[ORDER], between[ORDER];
	int at = 0, i;
	memset(frame, 0, PORT_VOICE_CODEC_BYTES);
	take_speech(encoder->speech, encoder->high_pass, samples);

	analyze(encoder->speech, measured_angles);
	for (i = 0; i < ORDER; i++)
	{
		int index = index_from_angle(encoder->angles, i, measured_angles[i]);
		put_bits(frame, &at, (unsigned int)index, angle_bits[i]);
		coded[i] = angle_from_index(encoder->angles, i, index);
		between[i] = first_half_angle(encoder->angles[i], coded[i]);
	}

	const struct search_bounds full = { LAG_MIN, LAG_MAX, 0, SHAPE_GAIN_MAX };
	search_half(encoder, first, encoder->speech + PART, between, full);
	put_bits(frame, &at, (unsigned int)(first->lag - LAG_MIN), LAG_BITS);
	put_bits(frame, &at, (unsigned int)first->pitch_index, PITCH_GAIN_BITS);
	put_bits(frame, &at, (unsigned int)first->gain_index, SHAPE_GAIN_BITS);
	put_bits(frame, &at, (unsigned int)(first->shape_index << 1 | first->sign), SHAPE_AND_SIGN_BITS);

	/* the second half's period and gain are counted from the first's */
	const struct search_bounds relative = { first->lag - CHANGE_BIAS, first->lag + CHANGE_MAX,
		first->gain_index - CHANGE_BIAS, first->gain_index + CHANGE_MAX };
	search_half(encoder, second, encoder->speech + 2 * PART, coded, relative);
	put_bits(frame, &at, (unsigned int)(second->lag - first->lag + CHANGE_BIAS), CHANGE_BITS);
	put_bits(frame, &at, (unsigned int)second->pitch_index, PITCH_GAIN_BITS);
	put_bits(frame, &at, (unsigned int)(second->gain_index - first->gain_index + CHANGE_BIAS), CHANGE_BITS);
	put_bits(frame, &at, (unsigned int)(second->shape_index << 1 | second->sign), SHAPE_AND_SIGN_BITS);
	memcpy(encoder->angles, coded, sizeof(coded));
}

/* ---- the voice mask ----
   The console measurements give the control scales. The short-time
   spectrum, the width of its smoothing and the breath level are our
   approximations. The game leaves the unmeasured robot control off. */

enum { OVERLAP = PORT_VOICE_MASK_OVERLAP, WINDOW = SAMPLES + OVERLAP, NYQUIST = WINDOW / 2,
	PITCH_LINE = 4 * SAMPLES, JOIN = PART / 2 };

struct frequency
{
	float real, imag;
};

/* Radix-two Fourier transform in place. Each pass combines two transforms
   half as long. The inverse uses the opposite turn and leaves the division
   by WINDOW to the output gain. */
static void transform(struct frequency *x, int inverse)
{
	int i, j, half;
	for (i = 1, j = 0; i < WINDOW; i++)
	{
		int bit = WINDOW / 2;
		while (j & bit)
		{
			j ^= bit;
			bit >>= 1;
		}
		j |= bit;
		if (i < j)
		{
			struct frequency swap = x[i];
			x[i] = x[j];
			x[j] = swap;
		}
	}
	for (half = 1; half < WINDOW; half *= 2)
	{
		float turn = (inverse ? 3.14159265f : -3.14159265f) / half;
		float c = cosf(turn), s = sinf(turn), xpart = 1, ypart = 0;
		for (j = 0; j < half; j++)
		{
			for (i = j; i < WINDOW; i += 2 * half)
			{
				struct frequency a = x[i], b = x[i + half];
				float real = xpart * b.real - ypart * b.imag;
				float imag = xpart * b.imag + ypart * b.real;
				x[i].real = a.real + real;
				x[i].imag = a.imag + imag;
				x[i + half].real = a.real - real;
				x[i + half].imag = a.imag - imag;
			}
			float next = c * xpart - s * ypart;
			ypart = s * xpart + c * ypart;
			xpart = next;
		}
	}
}

static void spectrum_of(const float *samples, const float *window, struct frequency *x)
{
	int i;
	for (i = 0; i < WINDOW; i++)
	{
		x[i].real = samples[i];
		x[i].imag = 0;
	}
	for (i = 0; i < OVERLAP; i++)
	{
		x[i].real *= window[i];
		x[WINDOW - 1 - i].real *= window[i];
	}
	transform(x, 0);
}

/* Smooth over neighboring harmonics to measure the envelope. A triangular
   weight falls to zero five bins (156 Hz) either side of each frequency. */
static void envelope_of(const struct frequency *x, float *envelope)
{
	float power[NYQUIST + 1];
	int i, j;
	for (i = 0; i <= NYQUIST; i++)
		power[i] = x[i].real * x[i].real + x[i].imag * x[i].imag;
	for (i = 0; i <= NYQUIST; i++)
	{
		float sum = 5 * power[i];
		for (j = 1; j < 5; j++)
			sum += (5 - j) * (power[within(i - j, 0, NYQUIST)] + power[within(i + j, 0, NYQUIST)]);
		envelope[i] = sqrtf(sum / 25);
	}
}

/* Leave the phase of the voice alone. Read the envelope at the scaled
   frequency and put it on both the voice and a whisper of random phase.
   Measure their combined power so the gain can follow the spoken level. */
static float shape_spectrum(struct port_voice_mask *mask, struct frequency *x, const float *original,
	float scale, float voice)
{
	float envelope[NYQUIST + 1], before = 0, after = 0;
	float breath = 0.18f * (1 - voice);
	int i;
	envelope_of(x, envelope);
	if (!original)
		original = envelope;
	x[0].real = x[NYQUIST].real = 0;
	for (i = 1; i < NYQUIST; i++)
	{
		float from = scale * i;
		int bin = (int)from;
		float wanted = bin < NYQUIST ? original[bin] + (from - bin) * (original[bin + 1] - original[bin]) : 0;
		float gain = voice * wanted / (envelope[i] + 1);
		float real = x[i].real * gain, imag = x[i].imag * gain;
		if (breath > 0)
		{
			float angle = next_random(&mask->noise) * (6.28318531f / 65536);
			real += breath * wanted * cosf(angle);
			imag += breath * wanted * sinf(angle);
		}
		before += x[i].real * x[i].real + x[i].imag * x[i].imag;
		after += real * real + imag * imag;
		x[i].real = x[WINDOW - i].real = real;
		x[i].imag = imag;
		x[WINDOW - i].imag = -imag;
	}
	/* Breath is softer than voiced speech. Match the measured level
	   at the game's mix and keep full level for voice alone. */
	float level = sqrtf(voice * voice + breath * breath) * (1 + 0.40f * (1 - voice));
	return level * sqrtf(before / (after + 1)) / WINDOW;
}

static float line_at(const float *line, float place)
{
	int i = (int)place;
	return line[i] + (place - i) * (line[i + 1] - line[i]);
}

/* A pitch control without whisper reads the speech faster or slower.
   Every 10 ms choose the closest continuation within one low pitch
   period of the newest possible start. Crossfade the matching 5 ms.
   Even at 3.5 times speed the 120 samples span at most 420 of the 640. */
static void change_pitch(struct port_voice_mask *mask, float speed, float *samples)
{
	int i, start, best = 0;
	float least = 1.0e30f;
	int newest = PITCH_LINE - 2 - (int)((PART + JOIN - 1) * speed);
	memmove(mask->line, mask->line + PART, (PITCH_LINE - PART) * sizeof(float));
	memcpy(mask->line + PITCH_LINE - PART, samples, PART * sizeof(float));
	for (start = newest; start >= newest - LAG_MAX; start--)
	{
		float error = 0;
		for (i = 0; i < JOIN; i++)
		{
			float difference = line_at(mask->line + start, i * speed) - mask->join[i];
			error += difference * difference;
		}
		if (error < least)
		{
			least = error;
			best = start;
		}
	}
	for (i = 0; i < PART + JOIN; i++)
	{
		float value = line_at(mask->line + best, i * speed);
		if (i < JOIN)
			samples[i] = mask->join[i] + (value - mask->join[i]) * ((float)i / JOIN);
		else if (i < PART)
			samples[i] = value;
		else
			mask->join[i - PART] = value;
	}
}

void port_voice_mask_block(struct port_voice_mask *mask, float resonances, float source, const short *in, short *out)
{
	float scale = resonances >= 0 ? 0.65f + 0.85f * (resonances > 1 ? 1 : resonances) : 1;
	float voice = source >= 0 ? source : 1;
	float samples[WINDOW], window[OVERLAP], original[NYQUIST + 1], gain;
	struct frequency x[WINDOW];
	int i, shift = source < 0 && source != -1;

	if (resonances < 0 && !shift && voice == 1)
	{
		if (mask->active)
			memset(mask, 0, sizeof(*mask));
		if (out != in)
			memcpy(out, in, SAMPLES * sizeof(short));
		return;
	}
	mask->active = 1;
	/* The same taper before and after filtering makes the squared
	   sine and cosine of the overlapping ends add up to one. */
	for (i = 0; i < OVERLAP; i++)
		window[i] = sinf(1.57079633f * (i + 0.5f) / OVERLAP);
	for (i = 0; i < SAMPLES; i++)
		samples[i + OVERLAP] = in[i];
	if (shift)
	{
		float speed = source < -3.5f ? 3.5f : -source;
		/* When both controls act, move the resonances from their
		   original frequencies, before resampling moves them too. */
		if (resonances >= 0)
		{
			memcpy(samples, mask->line + PITCH_LINE - OVERLAP, sizeof(mask->previous));
			spectrum_of(samples, window, x);
			envelope_of(x, original);
		}
		for (i = 0; i < SAMPLES; i += PART)
			change_pitch(mask, speed, samples + OVERLAP + i);
	}
	memcpy(samples, mask->previous, sizeof(mask->previous));
	memcpy(mask->previous, samples + SAMPLES, sizeof(mask->previous));
	spectrum_of(samples, window, x);
	gain = shape_spectrum(mask, x, shift && resonances >= 0 ? original : NULL, scale, voice);
	transform(x, 1);
	for (i = 0; i < OVERLAP; i++)
	{
		out[i] = sample_of(mask->tail[i] + gain * x[i].real * window[i]);
		mask->tail[i] = gain * x[SAMPLES + i].real * window[OVERLAP - 1 - i];
	}
	for (; i < SAMPLES; i++)
		out[i] = sample_of(gain * x[i].real);
}

/* ---- the decoder ---- */

void port_voice_decoder_start(struct port_voice_decoder *decoder)
{
	memset(decoder, 0, sizeof(*decoder));
	memcpy(decoder->angles, angle_mean, sizeof(angle_mean));
	decoder->lag = LAG_MAX;
	decoder->noise = 1;
	decoder->post_gain = 1.0f;
}

/* the most a half's samples squared may add up to in a decoder: 1,000
   times the loudest sample all through. Full-scale speech stays far below */
static const float loudest = 8.0e16f;

/* Turns half a frame of excitation into speech samples and returns 1
   on success. It brings out the peaks of the spectrum a little because
   the coder's noise is audible between them.
   It returns 0 if the energy of the excitation, the unfiltered speech
   or the filtered speech reaches the limit or is NaN. The caller must
   then reset the decoder. */
static int sound_of(struct port_voice_decoder *decoder, const float *a, const float *excitation, short *samples)
{
	float plain[PART], drawn[PART], near_peaks[ORDER], far_peaks[ORDER], before, after, level;
	int i;
	all_pole(a, excitation, plain, PART, decoder->synthesis);
	widen(a, 0.60f, far_peaks);
	widen(a, 0.76f, near_peaks);
	all_zero(far_peaks, plain, drawn, PART, decoder->post_in);
	all_pole(near_peaks, drawn, drawn, PART, decoder->post_out);
	/* each sample less a fifth of the one before: the high tones get a little stronger */
	for (i = 0; i < PART; i++)
	{
		float value = drawn[i];
		drawn[i] = value - 0.2f * decoder->post_tilt;
		decoder->post_tilt = value;
	}
	before = dot(plain, plain, PART) + 1.0f;
	after = dot(drawn, drawn, PART) + 1.0f;
	/* not "or more than": a sum that is NaN is not below it either */
	if (!(before < loudest && after < loudest && dot(excitation, excitation, PART) < loudest))
		return 0;
	/* The sound is to be as loud as it was before these filters. The gain goes a
	   twentieth of the way there with each sample, so that it never jumps. */
	level = sqrtf(before / after);
	for (i = 0; i < PART; i++)
	{
		decoder->post_gain += 0.05f * (level - decoder->post_gain);
		samples[i] = sample_of(drawn[i] * decoder->post_gain);
	}
	return 1;
}

/* Reads one half frame and returns its shape index and sign packed in
   one byte. It stores the pitch period and both gains in the decoder
   and writes the shape gain index to *gain_index. The second half gives
   the changes in period and shape gain index from the first half. */
static int read_half(struct port_voice_decoder *decoder, const unsigned char *frame, int *at, int second, int *gain_index)
{
	int lag = (int)get_bits(frame, at, second ? CHANGE_BITS : LAG_BITS), gain;
	decoder->lag = within(second ? decoder->lag + lag - CHANGE_BIAS : lag + LAG_MIN, LAG_MIN, LAG_MAX);
	decoder->pitch_gain = pitch_gains[get_bits(frame, at, PITCH_GAIN_BITS)];
	gain = (int)get_bits(frame, at, second ? CHANGE_BITS : SHAPE_GAIN_BITS);
	*gain_index = within(second ? *gain_index + gain - CHANGE_BIAS : gain, 0, SHAPE_GAIN_MAX);
	decoder->shape_gain = shape_gain_of(*gain_index);
	return (int)get_bits(frame, at, SHAPE_AND_SIGN_BITS);
}

/* Returns a random shape and sign for half of a lost frame.
   Keeps the last pitch period and reduces both gains each half frame. */
static int fill_half(struct port_voice_decoder *decoder)
{
	float fade = decoder->lost == 1 ? 0.9f : 0.6f;
	decoder->pitch_gain = (decoder->pitch_gain > 0.95f ? 0.95f : decoder->pitch_gain) * fade;
	decoder->shape_gain *= fade;
	return (int)(next_random(&decoder->noise) & 0xff);
}

/* the sound of a half with these angles and this coded shape */
static void make_half(struct port_voice_decoder *decoder, const float *angles, int coded_shape, short *samples)
{
	float a[ORDER], part[PART], shape[PART], excitation[PART];
	float gain = coded_shape & 1 ? -decoder->shape_gain : decoder->shape_gain;
	predictor_of(angles, a);
	pitch_part(decoder->excitation, decoder->lag, part);
	shape_samples(coded_shape >> 1, decoder->lag, decoder->pitch_gain, shape);
	mix_excitation(decoder->excitation, excitation, part, decoder->pitch_gain, shape, gain);
	if (!sound_of(decoder, a, excitation, samples))
	{
		port_voice_decoder_start(decoder);
		memset(samples, 0, sizeof(short) * PART);
	}
}

void port_voice_decode(struct port_voice_decoder *decoder, const unsigned char *frame, short *samples)
{
	float coded[ORDER], between[ORDER];
	int at = 0, i, second, gain_index = 0;
	decoder->lost = frame ? 0 : decoder->lost + 1;
	for (i = 0; i < ORDER; i++)
	{
		coded[i] = frame ? angle_from_index(decoder->angles, i, (int)get_bits(frame, &at, angle_bits[i])) : decoder->angles[i];
		between[i] = first_half_angle(decoder->angles[i], coded[i]);
	}
	for (second = 0; second < 2; second++)
	{
		int coded_shape = frame ? read_half(decoder, frame, &at, second, &gain_index) : fill_half(decoder);
		make_half(decoder, second ? coded : between, coded_shape, samples + second * PART);
	}
	memcpy(decoder->angles, coded, sizeof(coded));
}

#else

/* an empty file is not valid C; the port stays offline */
typedef int port_online_voice_codec_offline;

#endif
