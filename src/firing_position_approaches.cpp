// @flags /O2 /arch:SSE /Gr
/* Two helpers for the way to a firing position: where an actor has to stand to take a cover pose there, and
   which flight points belong to the area of the position. */

#include "string_handles.h"
#include "base_definitions.h"
#include "path_point_positions.h"
#include "slot_handler.h"
#include <string.h>
#include "firing_position_approaches.h"
#include "path_transitions.h"
#include "path_sector_traces.h"
#include "pathfinding_surfaces.h"

enum
{
	_cover_pose_1 = 1,
	_cover_pose_2 = 2,
	_cover_pose_3 = 3,
	_flight_point_access_untested = 0,
	k_flight_point_limit = 30,
	k_flight_group_mark_words = 2
};

// Tests whether the actor can reach the start of cover pose 1, 2 or 3 or its alternate animation.
// The start uses the height of cover_point. Without an actor the test uses cover_point itself.
// Both outputs are optional. A missing animation or a blocked horizontal approach gives false.
// @retail 0x29da40
bool __stdcall firing_position_find_cover_start(long actor_index, s_path_node_position const *origin, long sector_index,
	short pose_type, bool alternate, point3f const *cover_point, vector3f const *cover_direction,
	s_path_node_position *start_point_out, long *sector_out)
{
	bool result = false;
	long mode;
	switch (pose_type)
	{
	case _cover_pose_1:
		mode = alternate ? _animation_peek_1 : _animation_cover_1;
		break;
	case _cover_pose_2:
		mode = alternate ? _animation_peek_2 : _animation_cover_2;
		break;
	case _cover_pose_3:
		mode = alternate ? _animation_peek_3 : _animation_cover_3;
		break;
	default:
		goto done;
	}
	if (mode != NONE)
	{
		point3f start_point;
		transform4x3f start_transform;
		bool has_start = true;
		if (actor_index != NONE)
		{
			s_actor_view *actor = actor_get(actor_index);
			if (path_build_animation_start_transform(actor->unit_index, mode, _animation_enter, cover_point, cover_direction, &start_transform))
				start_point = start_transform.position;
			else
				has_start = false;
		}
		else
			start_point = *cover_point;
		if (has_start)
		{
			start_point.z = cover_point->z;
			long reached_sector;
			if (path_find_reachable_sector(&origin->point, &start_point, sector_index, &reached_sector))
			{
				if (start_point_out)
				{
					start_point_out->point = start_point;
					start_point_out->output_index = origin->output_index;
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

struct s_flight_group_descriptor
{
	long point_count;
	long field_4;
};

struct s_flight_group_directory
{
	byte field_0[0x40];
	long group_count;
	s_flight_group_descriptor *groups;
};

/* An area of a zone. The first number of a link is the flight group. */
struct s_firing_area_path_links
{
	byte field_0[0x80];
	long link_count;
	short (*links)[2];
};

struct s_firing_zone_area_table
{
	byte field_0[0x30];
	long area_count;
	s_firing_area_path_links *areas;
};

__forceinline bool path_flight_group_is_marked(dword const *marks, long group_index)
{
	return (marks[group_index >> 5] & (1 << (group_index & 31))) != 0;
}

__forceinline void path_mark_flight_group(dword *marks, short const &group_index)
{
	marks[group_index >> 5] |= 1 << (group_index & 31);
}

// Adds up to 30 points in total from flight groups linked to area area_index in zone zone_index.
// The 64 bits in marked_groups let the loop skip repeated links within this area. A group already
// in the list before this call ends collection immediately.
// @retail 0x29db90
void path_collect_area_flight_points(s_flight_point_list *list, short zone_index, short area_index)
{
	if (list->point_count < k_flight_point_limit)
	{
		s_loaded_scenario *scenario = g_scenario;
		if (zone_index < 0 || zone_index >= scenario->zone_count)
			return;
		s_firing_zone_area_table *zone = &(scenario->firing_zones)[zone_index];
		if (area_index >= 0 && area_index < zone->area_count)
		{
			byte *pathfinding = (byte *)pathfinding_get_current_block();
			if (pathfinding && *(long *)(pathfinding + 0x6c) > 0)
			{
				s_flight_group_directory *directory = *(s_flight_group_directory **)(pathfinding + 0x70);
				dword marked_groups[k_flight_group_mark_words];
				memset(marked_groups, 0, sizeof(marked_groups));
				s_firing_area_path_links *area = &zone->areas[area_index];
				for (short link_index = 0; link_index < area->link_count; link_index++)
				{
					short *link = area->links[link_index];
					short linked_group = *link;
					if (!path_flight_group_is_marked(marked_groups, linked_group))
					{
						path_mark_flight_group(marked_groups, linked_group);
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
								list->points[list->point_count].group_index = *link;
								list->points[list->point_count].point_index = index_in_group;
								list->points[list->point_count].access_state = _flight_point_access_untested;
								list->point_count++;
								if (list->point_count >= k_flight_point_limit)
									return;
							}
							// The repeated limit check matches the original code.
							if (list->point_count >= k_flight_point_limit)
								return;
						}
					}
				}
			}
		}
	}
}
