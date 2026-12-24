// @flags /O2 /GL-
// Havok (third-party physics library): creating the service that reads the processor's time stamp counter.
#include "havok_processor_clock.h"

// The clock keeps no data of its own; the measured rate is a global in havok_processor_clock.cpp.
// @retail 0x2da2a0
c_havok_processor_clock *__cdecl havok_processor_clock_create()
{
	return new c_havok_processor_clock();
}
