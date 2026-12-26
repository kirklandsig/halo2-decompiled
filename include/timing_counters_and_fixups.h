/* A stopwatch on the processor's time stamp counter, which counts clock ticks. The file's name also speaks of
   fixups, but there are none here. */

#ifndef TIMING_COUNTERS_AND_FIXUPS_H
#define TIMING_COUNTERS_AND_FIXUPS_H

#include "base_definitions.h"

/* The caller keeps this counter across runs. Only a running counter adds ticks since start. */
struct timing_counter
{
	__int64 total; /* processor ticks in completed runs */
	__int64 start; /* timestamp of the last start or resume */
	bool stopped;
};

/* Clear the counter, start it and return it. */
timing_counter *__fastcall timing_counter_start(timing_counter *counter);

/* Return the ticks counted so far. Resume a stopped counter and leave a running one alone. */
__int64 __fastcall timing_counter_resume(timing_counter *counter);

/* Stops a counter and returns its total in ticks. A run that would come out negative counts as 0. */
__int64 __fastcall timing_counter_stop(timing_counter *counter);

/* Converts time stamp ticks to seconds, at 733,333,333 ticks to a second. */
double __fastcall timing_ticks_to_seconds(__int64 ticks);

#endif
