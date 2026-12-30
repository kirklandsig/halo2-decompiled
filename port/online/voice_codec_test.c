/* Checks the parts of the speech codec (voice_codec.c): the predictor, the
   indices of its angles, the pitch search, the excitation both ends remember
   and the voice mask. It includes voice_codec.c to reach the static functions, so build
   this file alone, with a C99 compiler and the math library. The native suite
   (build_test.py --native) runs it. The first check that fails ends it with status 1. */
#include <stdio.h>
#include <stdlib.h>

#ifndef PORT_ONLINE_NATIVE
#define PORT_ONLINE_NATIVE
#endif
#include "voice_codec.c"

static void expect(int ok, const char *what)
{
	if (!ok)
	{
		fprintf(stderr, "FAIL: %s\n", what);
		exit(1);
	}
}

/* Checks that the predictor uses the previous coefficients in reverse order
   before overwriting them. Three nonzero coefficients force an update that
   reads both ends of the previous predictor. The remaining coefficients
   leave it unchanged. */
static void check_predictor(void)
{
	float angles[ORDER] = {asinf(0.5f), asinf(-0.5f), asinf(0.25f)};
	float a[ORDER];
	predictor_of(angles, a);
	expect(fabsf(a[0] - 0.125f) < 1e-6f && fabsf(a[1] + 0.4375f) < 1e-6f && fabsf(a[2] - 0.25f) < 1e-6f,
		"the predictor uses the old coefficients in reverse order");
}

/* Every encoded angle must fit its allotted bits, even beyond either end. */
static void check_angle_indices(void)
{
	int i;
	for (i = 0; i < ORDER; i++)
	{
		int most = (1 << angle_bits[i]) - 1;
		expect(index_from_angle(angle_mean, i, -10.0f) == 0 &&
			index_from_angle(angle_mean, i, 10.0f) == most &&
			index_from_angle(angle_mean, i, angle_mean[i]) == (most + 1) / 2,
			"the angle index clips at both ends and rounds the midpoint up");
	}
}

/* Checks that the dot products of the best pitch survive the last, worse
   candidate. The best one, 100, lies between the two ends of the search: the
   only pulse, of 2, stands 100 samples back. One sample of excitation is heard as
   itself alone here. So the product with the target is 2 * 2 = 4, and the energy
   is 2 * 2 and the 1 that choose_pitch adds. */
static void check_pitch(void)
{
	struct port_voice_encoder encoder;
	struct half_frame half = {0};
	port_voice_encoder_start(&encoder);
	encoder.excitation[LAG_MAX + 1 - 100] = 2.0f;
	half.one_heard[0] = 1.0f;
	half.target[0] = 2.0f;
	choose_pitch(&encoder, &half, 99, 101);
	expect(half.lag == 100 && half.target_pitch == 4.0f && half.pitch_energy == 5.0f,
		"the shape search gets the winning pitch's dot products");
}

/* A second of sustained voice. The harmonics 120 Hz apart make the pitch
   measurable even as the two broad peaks at 720 and 1800 Hz move. */
enum { RATE = PORT_VOICE_CODEC_RATE };

static void vowel(short *samples)
{
	int i, n;
	double energy = 0;
	for (i = 0; i < RATE; i++)
	{
		double value = 0;
		for (n = 1; n <= 30; n++)
		{
			double a = (n * 120 - 720) / 120.0, b = (n * 120 - 1800) / 150.0;
			double size = 0.08 + 1 / (1 + a * a) + 0.8 / (1 + b * b);
			value += size * sin(2 * 3.14159265 * n * 120 * i / RATE);
		}
		samples[i] = (short)(value * 1000);
		energy += samples[i] * samples[i];
	}
	for (i = 0; i < RATE; i++)
		samples[i] = (short)(samples[i] * 2353 / sqrt(energy / RATE));
}

/* Measure the size of one harmonic over the last half second. */
static double harmonic(const short *samples, int hz)
{
	double x = 0, y = 0;
	int i;
	for (i = RATE / 2; i < RATE; i++)
	{
		double phase = 2 * 3.14159265 * hz * i / RATE;
		x += samples[i] * cos(phase);
		y += samples[i] * sin(phase);
	}
	return sqrt(x * x + y * y) * 4 / RATE;
}

static double likeness(const short *samples)
{
	double energy = 0, delayed = 0, across = 0;
	int i;
	for (i = RATE / 2; i < RATE; i++)
	{
		double x = samples[i], y = samples[i - 67];  /* 8000 / 120 */
		energy += x * x;
		delayed += y * y;
		across += x * y;
	}
	return across / sqrt(energy * delayed + 1);
}

static void disguise(short *samples, float resonances, float pitch, float whisper)
{
	struct port_voice_mask mask = {0};
	int i;
	for (i = 0; i < RATE; i += SAMPLES)
		port_voice_mask_block(&mask, resonances, port_voice_source(pitch, whisper), samples + i, samples + i);
}

/* Taking the mask off ends the overlap. No part of an earlier word
   should come through if the player puts it back on in silence. */
static void check_mask_off(void)
{
	struct port_voice_mask mask = {0};
	short in[SAMPLES] = {0}, out[SAMPLES];
	in[SAMPLES - 1] = 10000;
	port_voice_mask_block(&mask, 0.95f, 0.35f, in, out);
	in[SAMPLES - 1] = 0;
	port_voice_mask_block(&mask, -1, -1, in, out);
	expect(!memcmp(in, out, sizeof(in)), "with the mask off the samples pass unchanged");
	port_voice_mask_block(&mask, 0.95f, 0.35f, in, out);
	expect(!memcmp(in, out, sizeof(in)), "an old overlap never plays after the mask was off");
}

static void check_mask(void)
{
	static short samples[RATE], other[RATE];
	int i, p;
	double energy = 0, steps = 0, seams = 0;
	vowel(samples);
	memcpy(other, samples, sizeof(samples));
	disguise(samples, 0.95f, 0.5f, 0.35f);
	for (i = RATE / 2; i < RATE; i++)
	{
		double step = samples[i] - samples[i - 1];
		energy += samples[i] * samples[i];
		steps += step * step;
		if (i % SAMPLES == 0)
			seams += step * step;
	}
	double rms = sqrt(energy * 2 / RATE);
	printf("anonymous vowel: RMS %.0f, period correlation %.2f\n", rms, likeness(samples));
	expect(likeness(samples) > 0.78 && likeness(samples) < 0.97, "the whisper keeps the 120 Hz period with some breath");
	expect(rms > 930 && rms < 1210, "the masked vowel is about 1072 out of 2353");
	expect(harmonic(samples, 480) > harmonic(samples, 720) * 2 &&
		harmonic(samples, 1200) > harmonic(samples, 1800) * 2, "both resonances move down by a factor of 1.46");
	expect(seams * SAMPLES < 2 * steps, "the step at a block boundary is like any other");
	disguise(other, 0.95f, -1, 0.35f);
	expect(!memcmp(samples, other, sizeof(samples)), "whisper overrides pitch");
	vowel(samples);
	disguise(samples, 0.95f, 0.5f, -1);
	expect(harmonic(samples, 480) > harmonic(samples, 960) && harmonic(samples, 1200) > harmonic(samples, 1440),
		"resonances follow the original envelope even when the pitch doubles");
	vowel(samples);
	disguise(samples, 0, -1, -1);
	expect(harmonic(samples, 1080) > harmonic(samples, 720) * 2, "a zero resonance setting moves the peaks up");
	vowel(samples);
	memcpy(other, samples, sizeof(samples));
	disguise(samples, -1, 0, 1);
	expect(!memcmp(samples, other, sizeof(samples)), "a whisper value of one keeps the whole voice and its pitch");
	disguise(samples, -1, 0.5f, 0);
	expect(fabs(likeness(samples)) < 0.25, "no periodic voice remains at zero whisper value");
	for (p = 0; p <= 2; p++)
	{
		for (i = 0; i < RATE; i++)
			samples[i] = (short)(3000 * sin(2 * 3.14159265 * 120 * i / RATE));
		disguise(samples, -1, p * 0.5f, -1);
		expect(harmonic(samples, 60 + 180 * p) > 2000, "pitch alone multiplies by 0.5, 2 or 3.5");
	}
}

/* Checks that the encoder and the decoder remember the same excitation after
   every frame: one of silence, then a waveform that repeats. */
static void check_history(void)
{
	struct port_voice_encoder encoder;
	struct port_voice_decoder decoder;
	unsigned char frame[PORT_VOICE_CODEC_BYTES];
	short samples[SAMPLES] = {0}, heard[SAMPLES];
	int i, n;
	port_voice_encoder_start(&encoder);
	port_voice_decoder_start(&decoder);
	for (n = 0; n < 12; n++)
	{
		if (n == 1)
			for (i = 0; i < SAMPLES; i++)
				samples[i] = (short)((i % 40 - 20) * 300);
		port_voice_encode(&encoder, samples, frame);
		port_voice_decode(&decoder, frame, heard);
		expect(!memcmp(encoder.excitation, decoder.excitation, sizeof(encoder.excitation)),
			"both ends remember the same excitation");
	}
	expect(dot(encoder.excitation, encoder.excitation, LAG_MAX + 1) > 0, "the waveform produces sound");
}

int main(void)
{
	check_predictor();
	check_angle_indices();
	check_pitch();
	check_history();
	check_mask();
	check_mask_off();
	expect(first_half_angle(-0.75f, 0.25f) == -0.25f && first_half_angle(0.5f, 0.5f) == 0.5f,
		"the first half uses the midpoint and holds the last angle on a lost frame");
	puts("voice codec test: pass");
	return 0;
}
