// Check the byte at which a sound stream resumes after a pause. Test each format, channel layout and sample rate
// at four playback times.

#include "../../../src/sound_permutation_timing.cpp"
#include "check.h"

/* Checks that the byte offset for resuming playback counts only whole blocks on every channel.
   The format sets the samples and bytes per block. The type sets the channel count. */
static void port_test(void)
{
	static long const block_samples[5] = { 1, 64, 1, 1, 1 }, block_bytes[5] = { 2, 36, 2, 2, 1 };
	static long const rates[3] = { 22050, 44100, 32000 }, channels[3] = { 1, 2, 1 };
	static real const durations[4] = { 0.0f, 0.3701f, 1.3017f, 7.9013f };
	int wrong = 0;

	for (long format = 0; format < 5; format++)
		for (long type = 0; type < 3; type++)
		{
			int mismatches = 0;
			long bytes = 0, expected_bytes = 0;

			for (long rate = 0; rate < 3; rate++)
				for (long i = 0; i < 4; i++)
				{
					double samples = (double)rates[rate] * durations[i];

					expected_bytes = (long)(samples / block_samples[format]) * block_bytes[format] * channels[type];
					/* The port's sound_voice_restart_stream passes channel type first and format second. */
					bytes = sound_format_duration_to_bytes(type, format, rate, durations[i]);
					mismatches += bytes != expected_bytes;
				}
			if (mismatches)
				printf("format %d, type %d: %d of 12 wrong; 7.9 seconds at the last rate end at byte %d, not %d\n",
					(int)format, (int)type, mismatches, (int)bytes, (int)expected_bytes);
			wrong += mismatches;
		}
	port_check(!wrong, "a sound goes on at the byte it had played to, for each format, type and rate");
}
