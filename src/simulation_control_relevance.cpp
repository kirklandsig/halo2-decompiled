// @flags /O2 /arch:SSE /Gr
// The simulation uses the observers' positions and viewing directions to decide when a unit's
// next control update is due. The most relevant units get the shortest interval.

#include "base_definitions.h"
#include "simulation_event_dispatch_and_controls.h"
#include "real_math_types.h"
#include "marker_search.h"
#include "network_configuration_records.h"

struct s_relevance_observers;
real simulation_position_get_relevance(s_relevance_observers const *observers, point3f const *position, real maximum_distance);

__declspec(noinline) void __stdcall simulation_object_get_update_interval(long object_index, s_relevance_observers const *observers, real *relevance, long *value);

// Relevance ranges from 0 to 1. The update interval falls linearly between the two thresholds
// in the network configuration, by default from 1000 milliseconds at 0.6 to zero at 1.
// @retail 0x82a40
void __stdcall simulation_object_get_update_interval(long object_index, s_relevance_observers const *observers, real *relevance, long *value)
{
	point3f position;
	object_get_world_position(object_index, &position);
	real result = simulation_position_get_relevance(observers, &position, g_network_configuration.control_relevance_distance);
	*relevance = result;
	real upper = g_network_configuration.fast_update_relevance;
	long near_value = g_network_configuration.maximum_control_update_time;
	long far_value = g_network_configuration.minimum_control_update_time;
	real lower = g_network_configuration.slow_update_relevance;
	if (result >= upper)
	{
		*value = far_value;
		return;
	}
	long scaled;
	if (result <= lower)
		scaled = near_value;
	else
		scaled = (long)((real)near_value - (result - lower) / (upper - lower) * (real)(near_value - far_value));
	*value = scaled;
}
