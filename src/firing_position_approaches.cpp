// @flags /O2 /arch:SSE /Gr
/* Two helpers for the way to a firing position: where an actor has to stand to take a cover pose there, and
   which flight points belong to the area of the position. */

#include "base_definitions.h"
#include "path_point_positions.h"
#include "slot_handler.h"
#include <string.h>

bool path_build_animation_start_transform(long object_index, long mode, long set, point3f const *position,
	vector3f const *forward, transform4x3f *out);
bool path_find_reachable_sector(point3f const *origin, point3f const *target, long sector_index, long *output_sector);

// Finds where the actor has to stand to start its cover animation (pose_type 1 to 3, each with an alternate
// one) when that is placed at cover_point. False when it has no such animation or the way there from origin
// is blocked. Without an actor the point is cover_point itself. The two outputs are optional.
// @retail 0x29da40
bool __stdcall firing_position_find_cover_start(long actor_index, s_path_node_position const *origin, long sector_index,
	short pose_type, bool alternate, point3f const *cover_point, vector3f const *cover_direction,
	s_path_node_position *start_point_out, long *sector_out)
{
	bool result = false;
	long mode;
	switch (pose_type)
	{
	case 1: mode = alternate ? 0x10000229 : 0x110001b4; break;
	case 2: mode = alternate ? 0x1100022a : 0x120001b5; break;
	case 3: mode = alternate ? 0x0b0006c4 : 0x0c0006c3; break;
	default: goto done;
	}
	if (mode != NONE)
	{
		point3f start_point;
		transform4x3f start_transform;
		bool has_start = true;
		if (actor_index != NONE)
		{
			s_actor_view *actor = actor_get(actor_index);
			if (path_build_animation_start_transform(actor->unit_index, mode, 0x5000049, cover_point, cover_direction, &start_transform))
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

/* access_state is 0 while the way to the point is untested, then 1 for clear or 2 for blocked. */
struct s_flight_point_candidate
{
	short group_index;
	short point_index;
	short access_state;
};

struct s_flight_point_list
{
	s_flight_point_candidate points[30];
	short point_count;
};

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

long pathfinding_get_current_block(void);

__forceinline bool path_flight_group_is_marked(dword const *marks, long group_index)
{
	return (marks[group_index >> 5] & (1 << (group_index & 31))) != 0;
}

__forceinline void path_mark_flight_group(dword *marks, short const &group_index)
{
	marks[group_index >> 5] |= 1 << (group_index & 31);
}

// Adds the points of the flight groups that are linked to a firing area, until the list has 30. The area is
// range_index in the scenario's zone block_index. It stops altogether at the first group that is in the list
// already, so the groups linked after that one are left out. marked_groups has a bit for each of 64 groups.
// @retail 0x29db90
void path_collect_area_flight_points(s_flight_point_list *list, short block_index, short range_index)
{
	if (list->point_count < 30)
	{
		byte *scenario = (byte *)g_scenario;
		if (block_index < 0 || block_index >= *(long *)(scenario + 0x168))
			return;
		s_firing_zone_area_table *zone = &(*(s_firing_zone_area_table **)(scenario + 0x16c))[block_index];
		if (range_index >= 0 && range_index < zone->area_count)
		{
			byte *pathfinding = (byte *)pathfinding_get_current_block();
			if (pathfinding && *(long *)(pathfinding + 0x6c) > 0)
			{
				s_flight_group_directory *directory = *(s_flight_group_directory **)(pathfinding + 0x70);
				dword marked_groups[2];
				memset(marked_groups, 0, sizeof(marked_groups));
				s_firing_area_path_links *area = &zone->areas[range_index];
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
								list->points[list->point_count].access_state = 0;
								list->point_count++;
								if (list->point_count >= 30)
									return;
							}
							if (list->point_count >= 30)
								return;
						}
					}
				}
			}
		}
	}
}
