// Check the byte at which a sound stream resumes after a pause. Test each format, channel layout and sample rate
// at four playback times.

#include "../../../src/sound/sound_permutation_timing.cpp"
#include "check.h"

/* Check that the byte offset for resuming playback counts only whole blocks on every channel.
   The format sets the samples and bytes per block. Format 1 packs 64 samples into 36 bytes, format 4 has
   one byte per sample and the others have two (e_sound_format). The channel types in table order are
   mono, stereo and WMA. A compressed WMA stream counts as one channel. */
static void port_test(void)
{
	static struct { long samples_per_block, bytes_per_block; } const formats[] =
	{
		{ 1, 2 }, { 64, 36 }, { 1, 2 }, { 1, 2 }, { 1, 1 }
	};
	static long const rates[] = { 22050, 44100, 32000 }, channels[] = { 1, 2, 1 };
	static real const durations[] = { 0.0f, 0.3701f, 1.3017f, 7.9013f };
	int const cases = NUMBEROF(rates) * NUMBEROF(durations);
	int wrong = 0;

	for (long format = 0; format < NUMBEROF(formats); format++)
		for (long type = 0; type < NUMBEROF(channels); type++)
		{
			int mismatches = 0;
			long bytes = 0, expected_bytes = 0;

			for (long rate = 0; rate < NUMBEROF(rates); rate++)
				for (long i = 0; i < NUMBEROF(durations); i++)
				{
					double const samples = (double)rates[rate] * durations[i];
					long const blocks = (long)(samples / formats[format].samples_per_block);

					expected_bytes = blocks * formats[format].bytes_per_block * channels[type];
					/* The port's sound_voice_restart_stream passes channel type first and format second. */
					bytes = sound_format_duration_to_bytes(type, format, rate, durations[i]);
					mismatches += bytes != expected_bytes;
				}
			if (mismatches)
				printf("format %d, type %d: %d of %d wrong; 7.9 seconds at the last rate end at byte %d, not %d\n",
					(int)format, (int)type, mismatches, cases, (int)bytes, (int)expected_bytes);
			wrong += mismatches;
		}
	port_check(!wrong, "a sound goes on at the byte it had played to, for each format, type and rate");
}
