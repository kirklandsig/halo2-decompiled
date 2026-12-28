// @flags /O2 /Ob1 /arch:SSE /Gr
/* Tests straight flight paths for obstacles. A blocked firing position also counts as reachable
   if the actor can reach a cached point in a flight group linked to its area.
   A flight point is a waypoint in the air. A flight group is an ordered list of them.
   The cached points are in an s_flight_point_list. path_collect_area_flight_points fills it, and
   path_get_flight_point_access keeps the result of each test there.
   Start with firing_position_has_flight_access at the end. */

#include "collision_flags.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "firing_position_ownership.h"
#include "path_point_positions.h"
#include "bit_vector.h"
#include "flight_path_reachability.h"
#include "firing_position_approaches.h"
#include "scenario_squads.h"
#include "collision_queries.h"
#include "collision_result.h"
#include "firing_position_scoring.h"
#include "path_node_bindings.h"

#define k_flight_segment_end_tolerance_squared 0.1f

// Returns true if the straight flight path is clear after ignoring the two given objects.
// A hit less than about 0.32 units before the target does not count. The squared distance is compared with 0.1.
// @retail 0x29dd50
bool path_is_flight_segment_clear(point3f const *origin, point3f const *target, long ignored_object_index, long second_ignored_object_index)
{
	s_collision_test_result hit;
	hit.material_type = NONE;
	bool is_clear = true;
	vector3f segment;
	segment.i = target->x - origin->x;
	segment.j = target->y - origin->y;
	segment.k = target->z - origin->z;
	if (collision_trace_line(k_collision_path_clearance_mask, origin, &segment, ignored_object_index, second_ignored_object_index,
		&hit) && !(hit.t >= 1.0f))
	{
		real offset_x = target->x - origin->x;
		real offset_y = target->y - origin->y;
		real offset_z = target->z - origin->z;
		real remaining_fraction = 1.0f - hit.t;
		if (!(k_flight_segment_end_tolerance_squared >
			(offset_y * offset_y + (offset_x * offset_x + offset_z * offset_z)) *
			(remaining_fraction * remaining_fraction)))
			is_clear = false;
	}
	return is_clear;
}

// Returns whether the path to a cached flight point is clear or blocked. Only the first request tests the line,
// even if the origin or ignored object changes later. Without a flight group table it records the point as blocked.
// @retail 0x29de20
short path_get_flight_point_access(short cached_index, point3f const *origin, s_flight_point_list *flight_point_cache, long ignored_object_index)
{
	s_flight_point_candidate *cached_point = &flight_point_cache->points[cached_index];
	short access = cached_point->access_state;
	if (access == _flight_point_access_untested)
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;
		s_firing_position_flight_tables *flight_routes = NULL;
		// The flight directory is part of the structure's pathfinding data.
		if (structure->pathfinding_count > 0)
			flight_routes = (s_firing_position_flight_tables *)structure->pathfinding;
		access = _flight_point_access_blocked;
		if (flight_routes && flight_routes->flight_table_count > 0)
		{
			point3f *waypoint_position =
				&flight_routes->flight_tables->groups[cached_point->group_index].points[cached_point->point_index];
			access = path_is_flight_segment_clear(origin, waypoint_position, ignored_object_index, NONE) ?
				_flight_point_access_clear : _flight_point_access_blocked;
		}
		cached_point->access_state = access;
	}
	return access;
}

// Tells whether any flight point of a group is clear. It looks for a point already known to be clear before
// it tests new ones. A group that is not in the cache counts as out of reach.
// @retail 0x29de90
bool __stdcall path_group_has_reachable_point(long group_index, point3f const *origin, long ignored_object_index, s_flight_point_list *flight_point_cache)
{
	(void)&group_index; // Keep the address of the parameter, to match the original's code.
	bool is_reachable = false;
	bool is_group_cached = false;
	for (short cached_index = 0; cached_index < flight_point_cache->point_count; ++cached_index)
	{
		if (flight_point_cache->points[cached_index].group_index == group_index)
		{
			is_group_cached = true;
			if (flight_point_cache->points[cached_index].access_state == _flight_point_access_clear)
				is_reachable = true;
		}
	}
	if (!is_reachable && is_group_cached)
	{
		for (short tested_index = 0; tested_index < flight_point_cache->point_count; ++tested_index)
			if (flight_point_cache->points[tested_index].group_index == group_index &&
				path_get_flight_point_access(tested_index, origin, flight_point_cache, ignored_object_index) == _flight_point_access_clear)
			{
				is_reachable = true;
				break;
			}
	}
	return is_reachable;
}

// Tells whether any flight group linked to the area of a firing position has a clear flight point. The
// reference must name a position in a zone of the scenario; bit 15 of block_or_type marks dynamic sets.
// Each link names a particular point, but any cached point in its group will do.
// tested_groups has a bit for each of 64 groups, so that no group is tested twice.
// @retail 0x29df30
bool __stdcall firing_position_has_reachable_waypoint(point3f const *origin, long ignored_object_index, s_reference firing_position, s_flight_point_list *flight_point_cache)
{
	bool is_reachable = false;
	short zone_index = firing_position.block_or_type;
	if (!(zone_index & k_dynamic_firing_position_flag))
	{
		s_firing_position_definition_view *position_definition = firing_position_resolve_reference(firing_position);
		if (position_definition && zone_index >= 0)
		{
			s_loaded_scenario *scenario = g_scenario;
			if (zone_index < scenario->zone_count)
			{
				s_scenario_firing_zone *zone = &scenario->candidate_zones[(word)zone_index];
				short position_area = position_definition->area_index;
				if (position_area >= 0 && position_area < zone->area_count)
				{
					s_firing_area *area = &zone->areas[position_area];
					dword tested_groups[k_flight_group_mask_words];
					memset(tested_groups, 0, sizeof(tested_groups));
					for (short link_index = 0; link_index < area->link_count; ++link_index)
					{
						s_area_flight_link *link = &area->links[link_index];
						if (!bit_vector_test(tested_groups, link->group_index))
						{
							bit_vector_set(tested_groups, link->group_index, true);
							if (path_group_has_reachable_point(link->group_index, origin, ignored_object_index, flight_point_cache))
							{
								is_reachable = true;
								break;
							}
						}
					}
				}
			}
		}
	}
	return is_reachable;
}

// Returns both halves of a reference as one number so a single comparison tests both halves.
PRIVATE __forceinline long firing_position_reference_value(s_reference reference)
{
	return *(long *)&reference;
}

// Returns true if the actor can fly straight to the firing position or reach a cached point
// in a flight group linked to its area.
// binding_index identifies the path node used to convert the position to world coordinates.
// NONE means the point is already in world coordinates. If conversion fails, the test uses
// the stored point as it stands.
// A blocked direct path requires a valid zone reference and a cache for the second test.
// Any reachable cached point in a linked group suffices. The rest of the route is not tested.
// @retail 0x29e050
bool firing_position_has_flight_access(point3f const *origin, long ignored_object_index, s_firing_position_source_record *position_record,
	s_reference reference, s_flight_point_list *flight_point_cache)
{
	bool has_access = false;
	point3f target_position;
	if (position_record->binding_index == NONE ||
		!path_node_point_to_world(position_record->binding_index, &position_record->position, &target_position))
		target_position = position_record->position;
	bool is_blocked = !path_is_flight_segment_clear(origin, &target_position, ignored_object_index, NONE);
	if (is_blocked && flight_point_cache &&
		firing_position_reference_value(reference) != firing_position_reference_value(g_firing_position_none) &&
		!(reference.block_or_type & k_dynamic_firing_position_flag))
		is_blocked = !firing_position_has_reachable_waypoint(origin, ignored_object_index, reference, flight_point_cache);
	if (!is_blocked)
		has_access = true;
	return has_access;
}
