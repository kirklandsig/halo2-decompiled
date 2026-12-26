/* Havok uses the processor time stamp counter as its clock. The first request for its rate
   measures how many ticks make up one second. */

#ifndef HAVOK_PROCESSOR_CLOCK_H
#define HAVOK_PROCESSOR_CLOCK_H

#include "havok_stream_services.h"
#include "havok_array_service.h"
#include "layout_checks.h"

/* All users of the physics clock share the measured rate. */
class c_havok_processor_clock : public c_havok_reference_base
{
public:
	HAVOK_REFERENCED_NEW(k_havok_service_memory_class)

	virtual unsigned __int64 havok_clock_get_ticks();

	/* Convert the lowest tick ratio from ten trials to processor ticks per second and cache that rate. */
	virtual unsigned __int64 havok_clock_get_ticks_per_second();
};

CHECK_SIZE(c_havok_processor_clock, 8);

#endif
