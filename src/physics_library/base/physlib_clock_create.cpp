// @flags /O2 /GL-
// Creating the service that reads the processor's time stamp counter.
#include "physlib_processor_clock.h"

// Creates and returns a processor clock. The clock keeps no data of its own.
// All clocks share the measured rate stored in a global in physlib_processor_clock.cpp.
// @retail 0x2da2a0
c_physlib_processor_clock *__cdecl physlib_processor_clock_create()
{
	return new c_physlib_processor_clock();
}
