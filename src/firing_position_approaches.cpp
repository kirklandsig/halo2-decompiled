// @flags /O2 /arch:SSE /Gr
// Ground actors need room to enter cover. Flying actors need waypoints linked to the area.

#include "string_handles.h"
#include "bit_vector.h"
#include "globals.h"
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
	k_flight_group_mark_words = 2
};

// Find the start of the cover or peek animation and test the horizontal path to it.
// Without an actor, test the path to the cover point itself.
// @retail 0x29da40
bool __stdcall firing_position_find_cover_start(long actor_index, s_path_node_position const *origin, long sector_index,
	short pose_type, bool alternate, point3f const *cover_point, vector3f const *cover_direction,
	s_path_node_position *start_point_out, long *sector_out)
{
	bool result = false;
	long animation_mode;
	switch (pose_type)
	{
	case _cover_pose_1:
		animation_mode = alternate ? _animation_peek_1 : _animation_cover_1;
		break;
	case _cover_pose_2:
		animation_mode = alternate ? _animation_peek_2 : _animation_cover_2;
		break;
	case _cover_pose_3:
		animation_mode = alternate ? _animation_peek_3 : _animation_cover_3;
		break;
	default:
		goto done;
	}
	if (animation_mode != NONE)
	{
		point3f start_point;
		transform4x3f start_transform;
		bool has_start = true;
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
	point3f *points;
};

struct s_flight_group_directory
{
	byte unknown00[0x40];
	long group_count;
	s_flight_group_descriptor *groups;
};

struct s_area_flight_link
{
	short group_index;
	short point_index;
};

// Each link contributes its entire group, regardless of the particular point it names.
struct s_firing_area_path_links
{
	byte unknown00[0x80];
	long link_count;
	s_area_flight_link *links;
};

struct s_firing_zone_area_table
{
	byte unknown00[0x30];
	long area_count;
	s_firing_area_path_links *areas;
};

struct s_firing_position_flight_tables
{
	byte unknown00[0x6c];
	long flight_table_count;
	s_flight_group_directory *flight_tables;
};

CHECK_SIZE(s_flight_group_descriptor, 8);
CHECK_OFFSET(s_flight_group_directory, groups, 0x44);
CHECK_SIZE(s_area_flight_link, 4);
CHECK_SIZE(s_firing_area_path_links, 0x88);
CHECK_SIZE(s_firing_zone_area_table, 0x38);
CHECK_OFFSET(s_firing_position_flight_tables, flight_tables, 0x70);

// Skip repeated links in this area. A group already in the list on entry ends collection.
// @retail 0x29db90
void path_collect_area_flight_points(s_flight_point_list *list, short zone_index, short area_index)
{
	if (list->point_count < (long)NUMBEROF(list->points))
	{
		s_loaded_scenario *scenario = g_scenario;
		if (zone_index < 0 || zone_index >= scenario->zone_count)
			return;
		s_firing_zone_area_table *zone = &scenario->firing_zones[zone_index];
		if (area_index >= 0 && area_index < zone->area_count)
		{
			s_firing_position_flight_tables *pathfinding = (s_firing_position_flight_tables *)pathfinding_get_current_block();
			if (pathfinding && pathfinding->flight_table_count > 0)
			{
				s_flight_group_directory *directory = pathfinding->flight_tables;
				dword marked_groups[k_flight_group_mark_words];
				memset(marked_groups, 0, sizeof(marked_groups));
				s_firing_area_path_links *area = &zone->areas[area_index];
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
