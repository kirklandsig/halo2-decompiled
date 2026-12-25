/* Two helpers for the way to a firing position: where an actor has to stand to take a cover pose there,
   and which flight points belong to the area of the position. */

#ifndef FIRING_POSITION_APPROACHES_H
#define FIRING_POSITION_APPROACHES_H

struct s_path_node_position;
union point3f;
union vector3f;
struct s_flight_point_list;

/* Tests whether the actor can reach the start of cover pose 1, 2 or 3 or its alternate animation. */
bool __stdcall firing_position_find_cover_start(
	long actor_index, s_path_node_position const *origin, long sector_index, short pose_type,
	bool alternate, point3f const *cover_point, vector3f const *cover_direction,
	s_path_node_position *start_point_out, long *sector_out);

/* Adds up to 30 points in total from flight groups linked to area range_index in zone block_index. */
void __fastcall path_collect_area_flight_points(
	s_flight_point_list *list, short block_index, short range_index);

#endif
