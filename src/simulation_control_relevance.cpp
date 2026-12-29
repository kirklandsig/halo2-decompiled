// @flags /O2 /arch:SSE /Gr
// The simulation uses the observers' positions and viewing directions to decide when a unit's
// next control update is due. The most relevant units get the shortest interval.

#include "base_definitions.h"
#include "simulation_event_dispatch_and_controls.h"
#include "real_math_types.h"
#include "network_configuration_records.h"
#include "simulation_relevance.h"
#include "simulation_entity_create.h"

// Computes a unit's relevance to the observers and the interval after which its next control update is due.
// This declaration keeps the function out of line, to match the original's code.
__declspec(noinline) void __stdcall simulation_object_get_update_interval(long object_index,
	s_relevance_observers const *observers, real *relevance, long *interval_milliseconds);

// Gives how much a unit matters to the players on the receiving machine, and the time after which its next
// control update is due. An earlier update can still be sent, by default at a lower priority
// (c_control_replicator::list_candidates).
// The relevance is the highest score that any of these observers gives the unit's position, from 0 to 1.
// The interval falls linearly between the two thresholds in the network configuration, by default from
// 1000 milliseconds at 0.6 to zero at 1.
// @retail 0x82a40
void __stdcall simulation_object_get_update_interval(long object_index,
	s_relevance_observers const *observers, real *relevance, long *interval_milliseconds)
{
	point3f position;
	object_get_world_position(object_index, &position);
	real unit_relevance = simulation_position_get_relevance(observers, &position,
		g_network_configuration.control_relevance_distance);
	*relevance = unit_relevance;
	real fast_threshold = g_network_configuration.fast_update_relevance;
	long maximum_interval = g_network_configuration.maximum_control_update_time;
	long minimum_interval = g_network_configuration.minimum_control_update_time;
	real slow_threshold = g_network_configuration.slow_update_relevance;
	if (unit_relevance >= fast_threshold)
	{
		*interval_milliseconds = minimum_interval;
		return;
	}
	long interval;
	if (unit_relevance <= slow_threshold)
		interval = maximum_interval;
	else
		interval = (long)((real)maximum_interval - (unit_relevance - slow_threshold) / (fast_threshold - slow_threshold) *
			(real)(maximum_interval - minimum_interval));
	*interval_milliseconds = interval;
}
