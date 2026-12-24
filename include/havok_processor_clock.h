// Havok uses the processor time stamp counter as its clock. The first request for its rate
// measures how many ticks make up one second.

#ifndef HAVOK_PROCESSOR_CLOCK_H
#define HAVOK_PROCESSOR_CLOCK_H
#include "havok_stream_services.h"
#include "havok_array_service.h"

// havok_processor_clock_create builds the clock. Its original virtual table at 0x412248 starts
// with the same deleting destructor as c_havok_startup_hook. Slots 1 and 2 read the count and rate.
class c_havok_processor_clock : public c_havok_reference_base
{
public:
	REFERENCED_NEW_2D88A0(0x13)
	virtual unsigned __int64 havok_clock_get_ticks();
	virtual unsigned __int64 havok_clock_get_ticks_per_second();
};

typedef char assert_empty_2da2a0_size[(sizeof(c_havok_processor_clock) == 8) ? 1 : -1];
#endif
