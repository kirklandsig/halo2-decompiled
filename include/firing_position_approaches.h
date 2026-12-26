/* Two helpers for the way to a firing position: where an actor has to stand to take a cover pose there,
   and which flight points belong to the area of the position. */

#ifndef FIRING_POSITION_APPROACHES_H
#define FIRING_POSITION_APPROACHES_H

#include "layout_checks.h"

struct s_path_node_position;
union point3f;
union vector3f;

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
CHECK_SIZE(s_flight_point_candidate, 6);
CHECK_OFFSET(s_flight_point_candidate, access_state, 4);
CHECK_SIZE(s_flight_point_list, 0xb6);
CHECK_OFFSET(s_flight_point_list, point_count, 0xb4);

/* Tests whether the actor can reach the start of cover pose 1, 2 or 3 or its alternate animation. */
bool __stdcall firing_position_find_cover_start(
	long actor_index, s_path_node_position const *origin, long sector_index, short pose_type,
	bool alternate, point3f const *cover_point, vector3f const *cover_direction,
	s_path_node_position *start_point_out, long *sector_out);

/* Append the area's flight points until the list fills or a group already on the list at entry comes up. */
void __fastcall path_collect_area_flight_points(
	s_flight_point_list *list, short zone_index, short area_index);

#endif
