#include "base_definitions.h"
#include "path_point_positions.h"
#include "slot_handler.h"
#include <string.h>
// @flags /O2 /arch:SSE /Gr

bool path_build_animation_start_transform(long arg_0, long arg_1, long arg_2, point3f const *arg_3,
	vector3f const *arg_4, transform4x3f *arg_5);
bool path_find_reachable_sector(point3f const *arg_0, point3f const *arg_1, long arg_2, long *arg_3);

// Adjusts a cover point for the chosen animation and returns its start point and sector if reachable.
// @retail 0x29da40
bool __stdcall firing_position_find_cover_start(long arg_0, s_path_node_position const *arg_1, long arg_2,
	short arg_3, bool arg_4, point3f const *arg_5, vector3f const *arg_6,
	s_path_node_position *arg_7, long *arg_8)
{
	bool local_0 = false;
	long local_1;
	switch (arg_3)
	{
	case 1: local_1 = arg_4 ? 0x10000229 : 0x110001b4; break;
	case 2: local_1 = arg_4 ? 0x1100022a : 0x120001b5; break;
	case 3: local_1 = arg_4 ? 0x0b0006c4 : 0x0c0006c3; break;
	default: goto local_5;
	}
	if (local_1 != NONE)
	{
		point3f local_2;
		transform4x3f local_3;
		bool local_8 = true;
		if (arg_0 != NONE)
		{
			s_actor_view *local_7 = actor_get(arg_0);
			if (path_build_animation_start_transform(local_7->unit_index, local_1, 0x5000049, arg_5, arg_6, &local_3))
				local_2 = local_3.position;
			else
				local_8 = false;
		}
		else
			local_2 = *arg_5;
		if (local_8)
		{
			local_2.z = arg_5->z;
			long local_4;
			if (path_find_reachable_sector(&arg_1->point, &local_2, arg_2, &local_4))
			{
				if (arg_7)
				{
					arg_7->point = local_2;
					arg_7->output_index = arg_1->output_index;
				}
				if (arg_8)
					*arg_8 = local_4;
				local_0 = true;
			}
		}
	}
local_5:
	return local_0;
}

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

__forceinline bool path_flight_group_is_marked(dword const *arg_0, long arg_1)
{
	return (arg_0[arg_1 >> 5] & (1 << (arg_1 & 31))) != 0;
}

__forceinline void path_mark_flight_group(dword *arg_0, short const &arg_1)
{
	arg_0[arg_1 >> 5] |= 1 << (arg_1 & 31);
}

// Adds untested points from flight groups linked to a firing area until the list reaches 30 entries.
// @retail 0x29db90
void path_collect_area_flight_points(s_flight_point_list *list, short block_index, short range_index)
{
	if (list->point_count < 30)
	{
		byte *scenario = (byte *)g_scenario;
		if (block_index < 0 || block_index >= *(long *)(scenario + 0x168))
			return;
		s_firing_zone_area_table *local_0 = &(*(s_firing_zone_area_table **)(scenario + 0x16c))[block_index];
		if (range_index >= 0 && range_index < local_0->area_count)
		{
			byte *local_1 = (byte *)pathfinding_get_current_block();
			if (local_1 && *(long *)(local_1 + 0x6c) > 0)
			{
				s_flight_group_directory *local_2 = *(s_flight_group_directory **)(local_1 + 0x70);
				dword local_3[2];
				memset(local_3, 0, sizeof(local_3));
				s_firing_area_path_links *local_4 = &local_0->areas[range_index];
				for (short local_5 = 0; local_5 < local_4->link_count; local_5++)
				{
					short *local_6 = local_4->links[local_5];
					short local_7 = *local_6;
					if (!path_flight_group_is_marked(local_3, local_7))
					{
						path_mark_flight_group(local_3, local_7);
						for (short local_8 = 0; local_8 < list->point_count; local_8++)
						{
							if (list->points[local_8].group_index == local_7)
								return;
						}
						if (local_7 >= 0 && local_7 < local_2->group_count)
						{
							s_flight_group_descriptor *local_9 = &local_2->groups[local_7];
							for (short local_10 = 0; local_10 < local_9->point_count; local_10++)
							{
								list->points[list->point_count].group_index = *local_6;
								list->points[list->point_count].point_index = local_10;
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
