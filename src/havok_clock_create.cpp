// @flags /O2 /GL-
// Havok (third-party physics library): creating the service that reads the processor's time stamp counter.
#include "havok_processor_clock.h"

// Creates and returns a processor clock. The clock keeps no data of its own.
// All clocks share the measured rate stored in a global in havok_processor_clock.cpp.
// @retail 0x2da2a0
c_havok_processor_clock *__cdecl havok_processor_clock_create()
{
	return new c_havok_processor_clock();
}
