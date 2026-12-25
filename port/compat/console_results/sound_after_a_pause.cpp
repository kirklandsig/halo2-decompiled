// port/compat/console_results/sound_after_a_pause.cpp: how far into its data a sound has played, for a stream that
// starts again after a pause (src/sound_permutation_timing.cpp, called by sound_voice_restart_stream in
// src/sound_playback.cpp).

#include "../../../src/sound_permutation_timing.cpp"
#include "check.h"

/* A sound's format says how its samples are packed, its type how many channels it has: a whole block of each channel is
   the least that can be played. 0, 2 and 3 hold a sample in two bytes, 4 in one, and 1 packs 64 of them in 36 bytes. */
static void port_test(void)
{
	static long const block_samples[5] = { 1, 64, 1, 1, 1 }, block_bytes[5] = { 2, 36, 2, 2, 1 };
	static long const rates[3] = { 22050, 44100, 32000 }, channels[3] = { 1, 2, 1 };
	static real const durations[4] = { 0.0f, 0.3701f, 1.3017f, 7.9013f };
	int wrong = 0;

	for (long format = 0; format < 5; format++)
		for (long type = 0; type < 3; type++)
		{
			int here = 0;
			long bytes = 0, right = 0;

			for (long rate = 0; rate < 3; rate++)
				for (long i = 0; i < 4; i++)
				{
					double samples = (double)rates[rate] * durations[i];

					right = (long)(samples / block_samples[format]) * block_bytes[format] * channels[type];
					/* (as sound_voice_restart_stream hands them over in the port) */
					bytes = sound_format_duration_to_bytes(type, format, rate, durations[i]);
					here += bytes != right;
				}
			if (here)
				printf("format %d, type %d: %d of 12 wrong; 7.9 seconds at the last rate end at byte %d, not %d\n",
					(int)format, (int)type, here, (int)bytes, (int)right);
			wrong += here;
		}
	port_check(!wrong, "a sound goes on at the byte it had played to, for each format, type and rate");
}
