#ifndef HAVOK_PROCESSOR_CLOCK_H
#define HAVOK_PROCESSOR_CLOCK_H
// Havok (third-party physics library): two of the services the library
// creates at start-up (havok_service_registration.cpp registers them).
#include "havok_stream_services.h"
#include "havok_array_service.h"

// the clock: the processor's time stamp counter, and how fast it counts.
// Retail's table is 0x412248: the deleting destructor (0x2da270, the same code
// as c_havok_startup_hook's), then havok_clock_get_ticks and havok_clock_get_ticks_per_second. The factory is havok_processor_clock_create.
class c_havok_processor_clock : public c_havok_reference_base
{
public:
	REFERENCED_NEW_2D88A0(0x13)
	// the time stamp counter
	virtual unsigned __int64 havok_clock_get_ticks();
	// its ticks per second, measured the first time
	virtual unsigned __int64 havok_clock_get_ticks_per_second();
};

typedef char assert_empty_2da2a0_size[(sizeof(c_havok_processor_clock) == 8) ? 1 : -1];
#endif
