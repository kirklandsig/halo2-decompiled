/* A stopwatch on the processor time stamp counter. */

#ifndef TIMING_COUNTERS_AND_FIXUPS_H
#define TIMING_COUNTERS_AND_FIXUPS_H

#include "base_definitions.h"

/* total holds the ticks of the finished runs; the present run counts from start unless stopped is set. */
struct timing_counter
{
	__int64 total;
	__int64 start;
	bool stopped;
};

/* Clears a counter and starts it. */
timing_counter *__fastcall timing_counter_start(timing_counter *c);

/* Lets a stopped counter run on and returns the ticks counted so far. */
__int64 __fastcall timing_counter_resume(timing_counter *c);

/* Stops a counter and returns its total in ticks. A run that would come out negative counts as 0. */
__int64 __fastcall timing_counter_stop(timing_counter *c);

/* Converts time stamp ticks to seconds, at 733,333,333 ticks to a second. */
double __fastcall timing_ticks_to_seconds(__int64 ticks);

#endif
