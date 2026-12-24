/* port: the port's own speech codec (voice_codec.h): 20 ms of speech at
   8,000 samples a second in 72 bits. Plain arithmetic, no host calls but
   the C library's mathematics.

   It is a linear-prediction coder with analysis by synthesis, the textbook
   kind. Each frame carries a short-term predictor (the shape of the
   mouth) and, for each half of the frame, an excitation made of two
   parts: the excitation one pitch period ago, and one of a fixed set of
   noise-like shapes. The encoder picks both by making the far end's sound
   for each choice and keeping the one nearest the speech, with the error
   weighted so that it hides under the loud parts of the spectrum.

   The 72 bits of a frame:
     30  the predictor: ten reflection coefficients, each as an angle (its
         arc sine) counted from part of the last frame's
      7  the first half's pitch period, 20 to 147 samples
      4  the second half's, 8 less to 7 more than the first's
      3  each half's share of the excitation a period ago, twice
      5  the first half's shape gain, in steps of 2.4 decibels
      4  the second half's, counted from the first's
      8  each half's shape, 1 of 128, and its sign, twice
   Any nine bytes decode to some sound, so a damaged frame does no harm.
   Frames made to do harm can still make the excitation grow from each to
   the next without end (a share above 1 of a period ago, over and over),
   past what a number holds; a decoder then gives no sound ever after. So
   one far louder than any speech starts again (sound_of's result).

   Everything here (the steps, the ranges, the shapes) is the port's own
   choice, set by measuring; a message coded by another codec does not
   decode. */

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

/* ---- the predictor's code ---- */

/* each reflection coefficient's angle: its bits, its usual value and the
   step, all measured over speech (angles in radians) */
static const int angle_bits[ORDER] = { 5, 5, 4, 3, 3, 2, 2, 2, 2, 2 };
static const float angle_mean[ORDER] = { -0.85f, 0.60f, -0.10f, 0.28f, 0.0f, 0.05f, -0.08f, 0.05f, 0.05f, 0.10f };
static const float angle_step[ORDER] = { 0.065f, 0.060f, 0.09f, 0.14f, 0.13f, 0.18f, 0.17f, 0.16f, 0.16f, 0.13f };
/* how much of the last frame's distance from the usual value is expected again */
static const float angle_carry = 0.4f;
static const float angle_most = 1.5f;

static const float pitch_gains[8] = { 0.0f, 0.2f, 0.4f, 0.55f, 0.7f, 0.82f, 0.94f, 1.08f };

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

/* the shape of an index: the same on every copy, made afresh each time
   (it is short) so nothing has to be set up or shared between threads */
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

/* a shape's samples, of energy about 1; a pitch period shorter than the
   half repeats it */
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

/* the predictor of a set of angles: 1 + a[0] z^-1 + ... */
static void predictor_of(const float *angles, float *a)
{
	int i, j;
	for (i = 0; i < ORDER; i++)
	{
		float k = sinf(angles[i]);
		float before[ORDER];
		memcpy(before, a, sizeof(float) * (size_t)i);
		for (j = 0; j < i; j++)
			a[j] = before[j] + k * before[i - 1 - j];
		a[i] = k;
	}
}

static void widen(const float *a, float by, float *out)
{
	float power = by;
	int i;
	for (i = 0; i < ORDER; i++, power *= by)
		out[i] = a[i] * power;
}

/* y = x / A; memory is the last ORDER outputs, the latest first */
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

/* y = A x; memory is the last ORDER inputs, the latest first */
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

static void push_history(float *history, const float *excitation)
{
	memmove(history, history + PART, sizeof(float) * (LAG_MAX + 1 - PART));
	memcpy(history + LAG_MAX + 1 - PART, excitation, sizeof(float) * PART);
}

/* ---- the encoder ---- */

void port_voice_encoder_start(struct port_voice_encoder *encoder)
{
	memset(encoder, 0, sizeof(*encoder));
	memcpy(encoder->angles, angle_mean, sizeof(angle_mean));
}

/* the predictor's angles for the samples of a frame and the half before it */
static void analyse(const float *speech, float *angles)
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
	r[0] = r[0] * 1.0003f + 1.0f;
	error = r[0];
	for (i = 0; i < ORDER; i++)
	{
		float before[ORDER], k = r[i + 1];
		for (j = 0; j < i; j++)
			k += a[j] * r[i - j];
		k = -k / error;
		if (k > 0.998f)
			k = 0.998f;
		if (k < -0.998f)
			k = -0.998f;
		memcpy(before, a, sizeof(float) * (size_t)i);
		for (j = 0; j < i; j++)
			a[j] = before[j] + k * before[i - 1 - j];
		a[i] = k;
		error *= 1.0f - k * k;
		angles[i] = asinf(k);
	}
}

/* what the next angle is counted from */
static float expected_angle(const float *last, int i)
{
	return angle_mean[i] + angle_carry * (last[i] - angle_mean[i]);
}

static float coded_angle(const float *last, int i, int index)
{
	float value = expected_angle(last, i) + angle_step[i] * ((float)index - 0.5f * (float)((1 << angle_bits[i]) - 1));
	return value > angle_most ? angle_most : value < -angle_most ? -angle_most : value;
}

static int code_angle(const float *last, int i, float value)
{
	int most = (1 << angle_bits[i]) - 1;
	int index = (int)floorf((value - expected_angle(last, i)) / angle_step[i] + 0.5f * (float)most + 0.5f);
	return index < 0 ? 0 : index > most ? most : index;
}

void port_voice_encode(struct port_voice_encoder *encoder, const short *samples, unsigned char *frame)
{
	float angles[ORDER], coded[ORDER], open[ORDER];
	int at = 0, i, half, first_lag = 0, first_gain = 0;
	memset(frame, 0, PORT_VOICE_CODEC_BYTES);

	/* the speech without its slowest part, after the half frame before it */
	memmove(encoder->speech, encoder->speech + SAMPLES, sizeof(float) * PART);
	for (i = 0; i < SAMPLES; i++)
	{
		float x = (float)samples[i];
		float y = x - encoder->high_pass[0] + 0.95f * encoder->high_pass[1];
		encoder->high_pass[0] = x;
		encoder->high_pass[1] = y;
		encoder->speech[PART + i] = y;
	}

	analyse(encoder->speech, open);
	for (i = 0; i < ORDER; i++)
	{
		int index = code_angle(encoder->angles, i, open[i]);
		put_bits(frame, &at, (unsigned int)index, angle_bits[i]);
		coded[i] = coded_angle(encoder->angles, i, index);
	}

	for (half = 0; half < 2; half++)
	{
		const float *speech = encoder->speech + PART + half * PART;
		float a[ORDER], near_peaks[ORDER], far_peaks[ORDER], memory[ORDER], memory_in[ORDER], memory_out[ORDER];
		float residual[PART], target[PART], h[PART], part[PART], heard[PART];
		float best_part[PART], best_heard[PART], best_shape[PART], best_shape_heard[PART], excitation[PART];
		float best, tp, pp, ts, ss, ps;
		int lag, low, high, best_lag, shape, best_index = 0, sign = 0, pitch_index = 0, gain_index = 0, j;

		/* the first half's predictor is midway between the last frame's
		   and this one's */
		for (i = 0; i < ORDER; i++)
			angles[i] = half ? coded[i] : 0.5f * (encoder->angles[i] + coded[i]);
		predictor_of(angles, a);
		widen(a, 0.92f, near_peaks);
		widen(a, 0.6f, far_peaks);

		/* what the excitation has to make: the speech less what the far
		   end's filter still rings with, weighted */
		for (i = 0; i < ORDER; i++)
			memory[i] = speech[-1 - i];
		all_zero(a, speech, residual, PART, memory);
		memcpy(memory, encoder->error, sizeof(memory));
		all_pole(a, residual, target, PART, memory);
		memcpy(memory_in, encoder->error, sizeof(memory_in));
		all_zero(near_peaks, target, target, PART, memory_in);
		memcpy(memory_out, encoder->weighted, sizeof(memory_out));
		all_pole(far_peaks, target, target, PART, memory_out);

		/* how one sample of excitation sounds, weighted */
		memset(h, 0, sizeof(h));
		h[0] = 1.0f;
		for (i = 0; i < ORDER; i++)
			h[i + 1] = near_peaks[i];
		memset(memory, 0, sizeof(memory));
		all_pole(a, h, h, PART, memory);
		memset(memory, 0, sizeof(memory));
		all_pole(far_peaks, h, h, PART, memory);

		/* the pitch period */
		low = half ? first_lag - 8 : LAG_MIN;
		high = half ? first_lag + 7 : LAG_MAX;
		if (low < LAG_MIN)
			low = LAG_MIN;
		if (high > LAG_MAX)
			high = LAG_MAX;
		best = -1.0f;
		best_lag = low;
		memset(best_part, 0, sizeof(best_part));
		memset(best_heard, 0, sizeof(best_heard));
		for (lag = low; lag <= high; lag++)
		{
			float with, energy, score;
			if (lag > low && lag > PART)
			{
				/* one sample more of history in front of the last lag's */
				float front = encoder->excitation[LAG_MAX + 1 - lag];
				for (i = PART - 1; i > 0; i--)
					heard[i] = heard[i - 1] + front * h[i];
				heard[0] = front * h[0];
			}
			else
			{
				pitch_part(encoder->excitation, lag, part);
				/* Each output still accumulates the products in pitch order. */
				memset(heard, 0, sizeof(heard));
				for (j = 0; j < PART; j++)
					for (i = j; i < PART; i++)
						heard[i] += part[j] * h[i - j];
			}
			with = dot(target, heard, PART);
			energy = dot(heard, heard, PART) + 1.0f;
			score = with > 0.0f ? with * with / energy : 0.0f;
			if (score > best * 1.04f)
			{
				best = score;
				best_lag = lag;
				memcpy(best_heard, heard, sizeof(best_heard));
			}
		}
		pitch_part(encoder->excitation, best_lag, best_part);
		if (!half)
		{
			first_lag = best_lag;
			put_bits(frame, &at, (unsigned int)(best_lag - LAG_MIN), 7);
		}
		else
			put_bits(frame, &at, (unsigned int)(best_lag - first_lag + 8), 4);

		/* the pitch part's gain, as it would be alone, for the shapes */
		tp = dot(target, best_heard, PART);
		pp = dot(best_heard, best_heard, PART) + 1.0f;
		for (i = 1; i < 8; i++)
		{
			float middle = 0.5f * (pitch_gains[i] + pitch_gains[i - 1]);
			if (tp > middle * pp)
				pitch_index = i;
		}

		/* the shape that makes the best of what is left; with each the
		   pitch part is taken as if its gain could still move */
		best = -1.0f;
		memset(best_shape, 0, sizeof(best_shape));
		memset(best_shape_heard, 0, sizeof(best_shape_heard));
		for (shape = 0; shape < SHAPES; shape++)
		{
			float with, energy, across, score;
			shape_samples(shape, best_lag, pitch_gains[pitch_index], part);
			memset(heard, 0, sizeof(heard));
			for (j = 0; j < PART; j++)
			{
				if (part[j] != 0.0f)
				{
					for (i = j; i < PART; i++)
						heard[i] += part[j] * h[i - j];
				}
			}
			with = dot(target, heard, PART);
			across = dot(best_heard, heard, PART);
			energy = dot(heard, heard, PART) + 1.0e-3f;
			if (pitch_index)
			{
				with -= across * tp / pp;
				energy -= across * across / pp;
				if (energy < 1.0e-3f)
					energy = 1.0e-3f;
			}
			score = with * with / energy;
			if (score > best)
			{
				best = score;
				best_index = shape;
				sign = with < 0.0f;
				memcpy(best_shape, part, sizeof(best_shape));
				memcpy(best_shape_heard, heard, sizeof(best_shape_heard));
			}
		}

		/* the shape's gain beside the pitch part's, as it is coded: the
		   shape was made with that pitch gain in it, so that one stays */
		ts = dot(target, best_shape_heard, PART) * (sign ? -1.0f : 1.0f);
		ps = dot(best_heard, best_shape_heard, PART) * (sign ? -1.0f : 1.0f);
		ss = dot(best_shape_heard, best_shape_heard, PART);
		low = half ? first_gain - 8 : 0;
		high = half ? first_gain + 7 : 31;
		best = 0.0f;
		gain_index = low < 0 ? 0 : low;
		for (i = gain_index; i <= high && i <= 31; i++)
		{
			float gain = shape_gain_of(i);
			float distance = gain * gain * ss - 2.0f * gain * (ts - pitch_gains[pitch_index] * ps);
			if (i == gain_index || distance < best)
			{
				best = distance;
				gain_index = i;
			}
		}
		put_bits(frame, &at, (unsigned int)pitch_index, 3);
		if (!half)
		{
			first_gain = gain_index;
			put_bits(frame, &at, (unsigned int)gain_index, 5);
		}
		else
			put_bits(frame, &at, (unsigned int)(gain_index - first_gain + 8), 4);
		put_bits(frame, &at, (unsigned int)(best_index << 1 | sign), 8);

		/* what the far end makes of it, and the error it leaves */
		{
			float pitch = pitch_gains[pitch_index], gain = shape_gain_of(gain_index) * (sign ? -1.0f : 1.0f);
			float made[PART];
			for (i = 0; i < PART; i++)
				excitation[i] = pitch * best_part[i] + gain * best_shape[i];
			push_history(encoder->excitation, excitation);
			/* the error's own filter: the residual less the excitation */
			for (i = 0; i < PART; i++)
				made[i] = residual[i] - excitation[i];
			memcpy(memory, encoder->error, sizeof(memory));
			memcpy(memory_in, encoder->error, sizeof(memory_in));
			all_pole(a, made, made, PART, memory);
			memcpy(encoder->error, memory, sizeof(encoder->error));
			all_zero(near_peaks, made, made, PART, memory_in);
			all_pole(far_peaks, made, made, PART, encoder->weighted);
		}
	}
	memcpy(encoder->angles, coded, sizeof(coded));
}

/* ---- the voice mask ----
   A block is taken apart as the encoder does it: the mouth's shape (the
   predictor) and the throat's sound (what is left without it). The
   throat's sound is read on at another pace, which changes its pitch, and
   the mouth's shape is put back, so that the words stay clear. A reader
   that is slower than the speech falls behind, and one that is faster runs
   out of it: it then jumps to where the sound goes on alike, which is a
   whole number of pitch periods on. Breath is noise as loud as the
   throat's sound. How the console's library made its masks is not in the
   game's source; the numbers are the game's, the way is the port's own. */

static float line_at(const float *line, float place)
{
	int i = (int)place;
	float part = place - (float)i;
	return line[i] + part * (line[i + 1] - line[i]);
}

/* the jump between least and most samples from place after which the line
   goes on most alike */
static int alike_jump(const float *line, float place, int least, int most)
{
	enum { LONG = 2 * PART };
	int start = (int)place, jump, best = least;
	float most_alike = -1.0e30f;
	for (jump = least; jump <= most; jump++)
	{
		float across, own;
		int count = LONG;
		if (start + jump < 0)
			continue;
		if (start + (jump > 0 ? jump : 0) + count > PORT_VOICE_MASK_LINE)
			count = PORT_VOICE_MASK_LINE - start - (jump > 0 ? jump : 0);
		if (count < PART / 2)
			break;
		across = dot(line + start, line + start + jump, count);
		own = dot(line + start + jump, line + start + jump, count);
		across = across * fabsf(across) / (own + 1.0f) / (float)count;
		if (across > most_alike)
		{
			most_alike = across;
			best = jump;
		}
	}
	return best;
}

void port_voice_mask_block(struct port_voice_mask *mask, float pitch, float whisper, const short *in, short *out)
{
	enum { MIX = PART / 2, NEWEST = PORT_VOICE_MASK_LINE - SAMPLES };
	float angles[ORDER], a[ORDER], memory[ORDER], voice[SAMPLES], made[SAMPLES], loud, breath, energy, gain;
	int i, jump = 0;
	if (pitch < 0.0f)
		pitch = 1.0f;
	else if (pitch < 0.25f)
		pitch = 0.25f;
	else if (pitch > 2.0f)
		pitch = 2.0f;
	whisper = whisper < 0.0f ? 0.0f : whisper > 1.0f ? 1.0f : whisper;

	memmove(mask->speech, mask->speech + SAMPLES, sizeof(float) * PART);
	for (i = 0; i < SAMPLES; i++)
	{
		float x = (float)in[i];
		float y = x - mask->high_pass[0] + 0.95f * mask->high_pass[1];
		mask->high_pass[0] = x;
		mask->high_pass[1] = y;
		mask->speech[PART + i] = y;
	}
	analyse(mask->speech, angles);
	predictor_of(angles, a);
	for (i = 0; i < ORDER; i++)
		memory[i] = mask->speech[PART - 1 - i];
	memmove(mask->line, mask->line + SAMPLES, sizeof(float) * NEWEST);
	all_zero(a, mask->speech + PART, mask->line + NEWEST, SAMPLES, memory);

	/* the reader's place moved with the line; far enough from both ends it
	   reads on, or else it jumps, and the two are mixed for a moment */
	mask->place -= (float)SAMPLES;
	if (mask->place < (float)SAMPLES)
	{
		int least = SAMPLES - (int)mask->place;
		if (mask->place < 0.0f)
			mask->place = 0.0f;            /* the first block */
		jump = alike_jump(mask->line, mask->place, least < LAG_MIN ? LAG_MIN : least, NEWEST - (int)mask->place - 2);
	}
	else if (mask->place + pitch * (float)SAMPLES + 2.0f > (float)PORT_VOICE_MASK_LINE)
	{
		int least = PORT_VOICE_MASK_LINE - 2 - (int)(pitch * (float)SAMPLES) - (int)mask->place;
		jump = alike_jump(mask->line, mask->place, -(int)mask->place, least > -LAG_MIN ? -LAG_MIN : least);
	}
	for (i = 0; i < SAMPLES; i++)
	{
		float from = mask->place + pitch * (float)i, value;
		if (!jump || i >= MIX)
			value = line_at(mask->line, from + (float)jump);
		else
		{
			float part = ((float)i + 0.5f) / (float)MIX;
			value = (1.0f - part) * line_at(mask->line, from) + part * line_at(mask->line, from + (float)jump);
		}
		voice[i] = value;
	}
	mask->place += (float)jump + pitch * (float)SAMPLES;

	loud = sqrtf(dot(voice, voice, SAMPLES) / (float)SAMPLES);
	for (i = 0; i < SAMPLES; i++)
	{
		breath = ((float)(next_random(&mask->noise) & 0x7fff) / 16384.0f - 1.0f) * 1.7f * loud;
		voice[i] = (1.0f - whisper) * voice[i] + whisper * breath;
	}
	all_pole(a, voice, made, SAMPLES, mask->synthesis);

	/* as loud as it was spoken */
	energy = dot(made, made, SAMPLES);
	gain = energy > 1.0f ? sqrtf(dot(mask->speech + PART, mask->speech + PART, SAMPLES) / energy) : 0.0f;
	if (gain > 4.0f)
		gain = 4.0f;
	for (i = 0; i < SAMPLES; i++)
	{
		float part = ((float)i + 0.5f) / (float)SAMPLES;
		float value = made[i] * (mask->gain + part * (gain - mask->gain));
		out[i] = (short)(value > 32767.0f ? 32767.0f : value < -32768.0f ? -32768.0f : value);
	}
	mask->gain = gain;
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

/* the sound of a half's excitation, with the peaks of its spectrum drawn
   out a little, where the coder's noise would be heard between them; 0
   when it is past any speech (or no number): the decoder has to start
   again */
static int sound_of(struct port_voice_decoder *decoder, const float *a, const float *excitation, short *samples)
{
	float plain[PART], drawn[PART], near_peaks[ORDER], far_peaks[ORDER], before, after, level;
	int i;
	all_pole(a, excitation, plain, PART, decoder->synthesis);
	widen(a, 0.60f, far_peaks);
	widen(a, 0.76f, near_peaks);
	all_zero(far_peaks, plain, drawn, PART, decoder->post_in);
	all_pole(near_peaks, drawn, drawn, PART, decoder->post_out);
	for (i = 0; i < PART; i++)
	{
		float value = drawn[i];
		drawn[i] = value - 0.2f * decoder->post_tilt;
		decoder->post_tilt = value;
	}
	before = dot(plain, plain, PART) + 1.0f;
	after = dot(drawn, drawn, PART) + 1.0f;
	/* not "or more than": a sum that is no number is not below it either */
	if (!(before < loudest && after < loudest && dot(excitation, excitation, PART) < loudest))
		return 0;
	level = sqrtf(before / after);
	for (i = 0; i < PART; i++)
	{
		float value;
		decoder->post_gain += 0.05f * (level - decoder->post_gain);
		value = drawn[i] * decoder->post_gain;
		samples[i] = (short)(value > 32767.0f ? 32767.0f : value < -32768.0f ? -32768.0f : value);
	}
	return 1;
}

void port_voice_decode(struct port_voice_decoder *decoder, const unsigned char *frame, short *samples)
{
	float coded[ORDER];
	int at = 0, i, half, first_gain = 0;
	if (frame)
	{
		for (i = 0; i < ORDER; i++)
			coded[i] = coded_angle(decoder->angles, i, (int)get_bits(frame, &at, angle_bits[i]));
		decoder->lost = 0;
	}
	else
	{
		memcpy(coded, decoder->angles, sizeof(coded));
		decoder->lost++;
	}
	for (half = 0; half < 2; half++)
	{
		float angles[ORDER], a[ORDER], part[PART], shape[PART], excitation[PART], pitch, gain;
		int lag, index;
		for (i = 0; i < ORDER; i++)
			angles[i] = half ? coded[i] : 0.5f * (decoder->angles[i] + coded[i]);
		predictor_of(angles, a);
		if (frame)
		{
			lag = (int)get_bits(frame, &at, half ? 4 : 7);
			lag = half ? decoder->lag + lag - 8 : lag + LAG_MIN;
			lag = lag < LAG_MIN ? LAG_MIN : lag > LAG_MAX ? LAG_MAX : lag;
			pitch = pitch_gains[get_bits(frame, &at, 3)];
			i = (int)get_bits(frame, &at, half ? 4 : 5);
			i = half ? first_gain + i - 8 : i;
			i = i < 0 ? 0 : i > 31 ? 31 : i;
			first_gain = i;
			gain = shape_gain_of(i);
			index = (int)get_bits(frame, &at, 8);
			decoder->shape_gain = gain;
			decoder->pitch_gain = pitch;
		}
		else
		{
			/* a lost frame: the last one goes on, quieter each time */
			float fade = decoder->lost == 1 ? 0.9f : 0.6f;
			lag = decoder->lag;
			decoder->pitch_gain = (decoder->pitch_gain > 0.95f ? 0.95f : decoder->pitch_gain) * fade;
			decoder->shape_gain *= fade;
			pitch = decoder->pitch_gain;
			gain = decoder->shape_gain;
			index = (int)(next_random(&decoder->noise) & 0xff);
		}
		decoder->lag = lag;
		pitch_part(decoder->excitation, lag, part);
		shape_samples(index >> 1, lag, pitch, shape);
		if (index & 1)
			gain = -gain;
		for (i = 0; i < PART; i++)
			excitation[i] = pitch * part[i] + gain * shape[i];
		push_history(decoder->excitation, excitation);
		if (!sound_of(decoder, a, excitation, samples + half * PART))
		{
			port_voice_decoder_start(decoder);
			memset(samples + half * PART, 0, sizeof(short) * PART);
		}
	}
	memcpy(decoder->angles, coded, sizeof(coded));
}

#else

/* an empty file is not valid C; the port stays offline */
typedef int port_online_voice_codec_offline;

#endif
