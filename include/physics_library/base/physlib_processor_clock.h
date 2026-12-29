/* The physics library uses the processor time stamp counter as its clock. The first request for its
   rate measures how many ticks make up one second. */

#ifndef PHYSLIB_PROCESSOR_CLOCK_H
#define PHYSLIB_PROCESSOR_CLOCK_H

#include "physlib_stream_services.h"
#include "physlib_array_service.h"
#include "layout_checks.h"

/* All users of the physics clock share the measured rate. */
class c_physlib_processor_clock : public c_physlib_reference_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_service_memory_class)

	virtual unsigned __int64 physlib_clock_get_ticks();

	/* Returns the number of processor ticks per second. The first call measures and caches the rate
	   using the lowest ratio of processor ticks to performance counter ticks in ten trials. */
	virtual unsigned __int64 physlib_clock_get_ticks_per_second();
};

CHECK_SIZE(c_physlib_processor_clock, 8);

#endif
