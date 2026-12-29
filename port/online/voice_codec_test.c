/* Checks the parts of the speech codec (voice_codec.c): the predictor, the
   indices of its angles, the pitch search, and the excitation that both ends
   remember. It includes voice_codec.c to reach the static functions, so build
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
	puts("voice codec test: pass");
	return 0;
}
