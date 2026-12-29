// @flags /O2 /GL-
// The physics clock reads processor ticks and calibrates them against the system performance counter.

#include "physlib_processor_clock.h"

// Reads the processor's timestamp counter in ticks. The push and pop match the original code.
// @retail 0x2da0d0
unsigned __int64 c_physlib_processor_clock::physlib_clock_get_ticks()
{
	unsigned __int64 ticks;
	__asm
	{
		push ebx
		pop ebx
		rdtsc
		mov dword ptr ticks, eax
		mov dword ptr ticks + 4, edx
	}
	return ticks;
}

extern "C" int __stdcall QueryPerformanceCounter(__int64 *count);
extern "C" int __stdcall QueryPerformanceFrequency(__int64 *frequency);

#define k_physlib_clock_initial_ratio_limit 1000000.0
enum
{
	k_physlib_clock_calibration_trials = 10,
	k_physlib_clock_trial_iterations = 5000
};

// A zero rate means the clock still needs calibration.
unsigned __int64 g_physlib_clock_ticks_per_second;

// Returns the cached processor tick rate or measures it on first use.
// Time the same loop with both counters ten times. Convert the smallest ratio of processor ticks
// to performance counter ticks into ticks per second and cache it.
// @retail 0x2da0f0
unsigned __int64 c_physlib_processor_clock::physlib_clock_get_ticks_per_second()
{
	if (g_physlib_clock_ticks_per_second == 0)
	{
		double ratio = k_physlib_clock_initial_ratio_limit;
		for (int tries = k_physlib_clock_calibration_trials; tries != 0; tries--)
		{
			unsigned __int64 const start_ticks = physlib_clock_get_ticks();
			__int64 start_count;
			QueryPerformanceCounter(&start_count);
			// Volatile keeps the timed loop from being optimized away.
			volatile int busy = 1;
			for (int round = k_physlib_clock_trial_iterations; round != 0; round--)
			{
				busy = busy * busy + busy;
			}
			unsigned __int64 const end_ticks = physlib_clock_get_ticks();
			__int64 end_count;
			QueryPerformanceCounter(&end_count);
			// The counter API writes a signed frequency into the unsigned rate's storage.
			QueryPerformanceFrequency((__int64 *)&g_physlib_clock_ticks_per_second);
			double const measured = (double)(end_ticks - start_ticks) / (double)(unsigned __int64)(end_count - start_count);
			if (measured < ratio)
			{
				ratio = measured;
			}
		}
		g_physlib_clock_ticks_per_second = (unsigned __int64)((double)g_physlib_clock_ticks_per_second * ratio);
	}
	return g_physlib_clock_ticks_per_second;
}
