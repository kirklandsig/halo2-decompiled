// Check which library function computes a speaker's gain. With or without optimization, the compiler
// must keep the call to pow for a power of two. Older Windows systems lack exp2.
// @with port/compat/console_results/power_of_two_library.c

#include "../../../src/sound/sound_speaker_gains.cpp"
#include "check.h"

/* Call counts from power_of_two_library.c. */
extern "C" int port_powers, port_powers_of_two, port_exp2s;

static void port_test(void)
{
	static const point3f places[] =
	{
		{ 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f },
		{ -0.6f, 0.3f, 0.2f }, { 0.25f, -0.5f, 0.75f }
	};
	int calls = 0, in_range = 0;

	for (int i = 0; i < NUMBEROF(places); i++)
	{
		for (long speaker = 0; speaker < k_sound_speaker_count; speaker++)
		{
			real share = sound_speaker_get_gain(&places[i], speaker, false);

			calls++;
			in_range += share >= 0.0f && share <= 1.0f;
		}
	}
	printf("%d calls: pow %d times, %d of them with two, exp2 %d times; %d shares from 0 to 1\n", calls, port_powers,
		port_powers_of_two, port_exp2s, in_range);
	port_check(port_exp2s == 0 && port_powers == calls && port_powers_of_two == calls,
		"a power of two asks pow, on every host the same function");
	port_check(in_range == calls, "a speaker's share of a sound");
}
