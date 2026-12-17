#ifndef HAVOK_SERVICES_2DA2A0_H
#define HAVOK_SERVICES_2DA2A0_H
// Havok (third-party physics library): two of the services the library
// creates at start-up (unknown_2d7540.cpp registers them).
#include "service_streams_2d8780.h"
#include "array_owner_2dc150.h"

// the clock: the processor's time stamp counter, and how fast it counts.
// Retail's table is 0x412248: the deleting destructor (0x2da270, the same code
// as class_2da270's), then 0x2da0d0 and 0x2da0f0. The factory is 0x2da2a0.
class empty_2da2a0 : public reference_base_318970
{
public:
	REFERENCED_NEW_2D88A0(0x13)
	// the time stamp counter
	virtual unsigned __int64 function_2da0d0();
	// its ticks per second, measured the first time
	virtual unsigned __int64 function_2da0f0();
};

typedef char assert_empty_2da2a0_size[(sizeof(empty_2da2a0) == 8) ? 1 : -1];
#endif
