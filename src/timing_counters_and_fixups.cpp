// @flags /O2 /Ob1 /Gr
// A stopwatch on the processor's time stamp counter, which counts clock ticks. The file's name also speaks of
// fixups, but there are none here.
#include "base_definitions.h"
#include <xtl.h>
#include "timing_counters.h"

#define k_tsc_ticks_per_second 733333333

__int64 timing_counter_peek(timing_counter *counter);

// Reads the time stamp counter. rdtsc leaves the ticks where a function returns its 64-bit result. The write to
// unused is in the original's code too.
static inline __int64 read_tsc(void)
{
	volatile __int64 unused = 0;
	__asm rdtsc
}

// Clears and starts the counter and returns its address.
// @retail 0x223af0
timing_counter *timing_counter_start(timing_counter *counter)
{
	((volatile timing_counter *)counter)->total = 0;
	counter->start = read_tsc();
	counter->stopped = false;
	return counter;
}

// Lets a stopped counter run on and returns the ticks counted so far.
// @retail 0x223b20
__int64 timing_counter_resume(timing_counter *counter)
{
	__int64 total = timing_counter_peek(counter);

	if (counter->stopped)
	{
		((volatile timing_counter *)counter)->stopped = false;
		counter->start = read_tsc();
	}
	return total;
}

/* The barrier in timing_counter_stop is there to match the original's code. */
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Stops a counter and returns its total in ticks. A run that would come out negative counts as 0.
// @retail 0x223b60
__int64 timing_counter_stop(timing_counter *counter)
{
	if (!counter->stopped)
	{
		_ReadWriteBarrier();
		__int64 delta = read_tsc() - counter->start;
		if (delta < 0)
			delta = 0;
		counter->total += delta;
		counter->stopped = true;
	}
	return counter->total;
}
#pragma function(_ReadWriteBarrier)

// Converts time stamp ticks to seconds, at 733,333,333 ticks to a second.
// @retail 0x223bb0
double timing_ticks_to_seconds(__int64 ticks)
{
	const __int64 frequency = k_tsc_ticks_per_second;
	__int64 whole_seconds = ticks / frequency;
	__int64 remaining_ticks = ticks - whole_seconds * frequency;
	return (double)remaining_ticks / (double)frequency + (double)whole_seconds;
}

// Returns the ticks counted so far without stopping the counter.
// @retail 0x223c20
__int64 timing_counter_peek(timing_counter *counter)
{
	__int64 total = counter->total;
	if (!counter->stopped)
	{
		__int64 delta = read_tsc() - counter->start;
		if (delta < 0)
			delta = 0;
		total += delta;
	}
	return total;
}
