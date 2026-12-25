// @flags /O2 /Ob1 /Gr
// A stopwatch on the processor time stamp counter.
#include "base_definitions.h"
#include <xtl.h>
#include "timing_counters_and_fixups.h"

__int64 timing_counter_peek(timing_counter *c);

static inline __int64 read_tsc(void)
{
	volatile __int64 t = 0;
	__asm rdtsc
}

// Clears a counter and starts it.
// @retail 0x223af0
timing_counter *timing_counter_start(timing_counter *c)
{
	((volatile timing_counter *)c)->total = 0;
	c->start = read_tsc();
	c->stopped = false;
	return c;
}

// Lets a stopped counter run on and returns the ticks counted so far.
// @retail 0x223b20
__int64 timing_counter_resume(timing_counter *c)
{
	__int64 total = timing_counter_peek(c);

	if (c->stopped)
	{
		((volatile timing_counter *)c)->stopped = false;
		c->start = read_tsc();
	}
	return total;
}

/* The barrier in timing_counter_stop is there to match the original's code. */
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Stops a counter and returns its total in ticks. A run that would come out negative counts as 0.
// @retail 0x223b60
__int64 timing_counter_stop(timing_counter *c)
{
	if (!c->stopped)
	{
		_ReadWriteBarrier();
		__int64 delta = read_tsc() - c->start;
		if (delta < 0) delta = 0;
		c->total += delta;
		c->stopped = true;
	}
	return c->total;
}
#pragma function(_ReadWriteBarrier)

// Converts time stamp ticks to seconds, at 733,333,333 ticks to a second.
// @retail 0x223bb0
double timing_ticks_to_seconds(__int64 ticks)
{
	const __int64 frequency = 733333333;
	__int64 q = ticks / frequency;
	__int64 r = ticks - q * frequency;
	return (double)r / (double)frequency + (double)q;
}

// Returns the ticks counted so far without stopping the counter.
// @retail 0x223c20
__int64 timing_counter_peek(timing_counter *c)
{
	__int64 total = c->total;
	if (!c->stopped)
	{
		__int64 delta = read_tsc() - c->start;
		if (delta < 0) delta = 0;
		total += delta;
	}
	return total;
}
