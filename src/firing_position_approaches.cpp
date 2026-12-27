// @flags /O2 /arch:SSE /Gr
// Tests the way to the start of a cover animation and collects the flight points linked to a firing area.
// Flight points are places in the air, kept in groups, by which a flying actor can come to the area.

#include "string_handles.h"
#include "bit_vector.h"
#include "globals.h"
#include "path_point_positions.h"
#include "slot_handler.h"
#include <string.h>
#include "firing_position_approaches.h"
#include "scenario_squads.h"
#include "path_transitions.h"
#include "path_sector_traces.h"
#include "pathfinding_surfaces.h"

// The side of its cover that an actor uses. The caller passes on e_cover_side (firing_position_scoring.cpp).
enum
{
	_cover_pose_right = 1,
	_cover_pose_left = 2,
	_cover_pose_center = 3
};

// Finds where the actor must stand to begin the animation into cover, or the one that peeks out of it, and tests the
// horizontal path from origin to that place. Returns true if the place can be reached. Then the optional outputs give
// the place, at the height of cover_point, and the sector (area of walkable ground) where the path ends.
// Without an actor, it tests the path to the cover point itself.
// @retail 0x29da40
bool __stdcall firing_position_find_cover_start(long actor_index, s_path_node_position const *origin, long sector_index,
	short pose_type, bool peek, point3f const *cover_point, vector3f const *cover_direction,
	s_path_node_position *start_point_out, long *sector_out)
{
	bool result = false;
	long animation_mode;
	switch (pose_type)
	{
	case _cover_pose_right:
		animation_mode = peek ? _animation_peek_1 : _animation_cover_1;
		break;
	case _cover_pose_left:
		animation_mode = peek ? _animation_peek_2 : _animation_cover_2;
		break;
	case _cover_pose_center:
		animation_mode = peek ? _animation_peek_3 : _animation_cover_3;
		break;
	default:
		goto done;
	}
	if (animation_mode != NONE)
	{
		point3f start_point;
		transform4x3f start_transform;
		bool has_start = true;
		// The entry animation determines where the actor must start.
		if (actor_index != NONE)
		{
			s_actor_view *actor = actor_get(actor_index);
			if (path_build_animation_start_transform(actor->unit_index, animation_mode, _animation_enter,
				cover_point, cover_direction, &start_transform))
				start_point = start_transform.position;
			else
				has_start = false;
		}
		else
			start_point = *cover_point;
		if (has_start)
		{
			// Use only the horizontal part of the animation's offset.
			start_point.z = cover_point->z;
			long reached_sector;
			if (path_find_reachable_sector(&origin->point, &start_point, sector_index, &reached_sector))
			{
				if (start_point_out)
				{
					start_point_out->point = start_point;
					start_point_out->binding_index = origin->binding_index;
				}
				if (sector_out)
					*sector_out = reached_sector;
				result = true;
			}
		}
	}
done:
	return result;
}

// Adds flight points from groups linked to the given area of the zone. Skips repeated links within
// the area, but stops collecting if a group was already in the list on entry.
// @retail 0x29db90
void path_collect_area_flight_points(s_flight_point_list *list, short zone_index, short area_index)
{
	if (list->point_count < (long)NUMBEROF(list->points))
	{
		s_loaded_scenario *scenario = g_scenario;
		if (zone_index < 0 || zone_index >= scenario->zone_count)
			return;
		s_scenario_firing_zone *zone = &scenario->candidate_zones[zone_index];
		if (area_index >= 0 && area_index < zone->area_count)
		{
			s_firing_position_flight_tables *pathfinding = (s_firing_position_flight_tables *)pathfinding_get_current_block();
			if (pathfinding && pathfinding->flight_table_count > 0)
			{
				s_flight_group_directory *directory = pathfinding->flight_tables;
				dword marked_groups[k_flight_group_mask_words];
				memset(marked_groups, 0, sizeof(marked_groups));
				s_firing_area *area = &zone->areas[area_index];
				for (short link_index = 0; link_index < area->link_count; link_index++)
				{
					s_area_flight_link *link = &area->links[link_index];
					short linked_group = link->group_index;
					if (!bit_vector_test(marked_groups, linked_group))
					{
						bit_vector_set(marked_groups, linked_group, true);
						for (short i = 0; i < list->point_count; i++)
						{
							if (list->points[i].group_index == linked_group)
								return;
						}
						if (linked_group >= 0 && linked_group < directory->group_count)
						{
							s_flight_group_descriptor *group = &directory->groups[linked_group];
							for (short index_in_group = 0; index_in_group < group->point_count; index_in_group++)
							{
								list->points[list->point_count].group_index = link->group_index;
								list->points[list->point_count].point_index = index_in_group;
								list->points[list->point_count].access_state = _flight_point_access_untested;
								list->point_count++;
								if (list->point_count >= (long)NUMBEROF(list->points))
									return;
							}
							// The repeated limit check matches the original code.
							if (list->point_count >= (long)NUMBEROF(list->points))
								return;
						}
					}
				}
			}
		}
	}
}
