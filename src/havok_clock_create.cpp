// @flags /O2 /GL-
// Havok (third-party physics library): creates an object with no fields of
// its own.
#include "havok_services_2da2a0.h"

// Creates the service that reads the processor clock.
// @retail 0x2da2a0
c_havok_processor_clock *__cdecl havok_processor_clock_create()
{
	return new c_havok_processor_clock();
}
