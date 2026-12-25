#ifndef ACTOR_MOVEMENT_GOALS_H
#define ACTOR_MOVEMENT_GOALS_H

#include "base_definitions.h"

/* This interface gives an actor a point to move to. */

#include "path_point_positions.h"
#include "layout_checks.h"

/* This view starts at goal_type in s_actor_view. */
struct s_actor_movement_goal
{
	short goal_type;
	bool can_pass_through;
	byte field_3;
	real pass_through_speed;
	real speed_scale;
	s_path_node_position goal_target;
	long goal_sector_index;
	real arrival_radius_override;
	real prop_radius;
	bool has_pass_direction;
	bool has_facing_override;
	byte field_2a[0x38 - 0x2a];
	long target_object_index;
	bool is_cover_goal;
};
CHECK_OFFSET(s_actor_movement_goal, goal_target, 0xc);
CHECK_OFFSET(s_actor_movement_goal, goal_sector_index, 0x1c);
CHECK_OFFSET(s_actor_movement_goal, target_object_index, 0x38);

/* Ground actors need a sector. An unchanged goal only checks the route when an update is due. */
bool actor_set_point_goal(long actor_index, s_path_node_position const *point, long sector_index, long target_object_index, bool can_pass_through);

struct s_actor_cover_pose;
struct s_reference;
struct s_actor_cover_marker;

/* Sends the actor to the start of a cover animation (pose 1 to 3). */
bool __fastcall actor_set_cover_pose_goal(
	s_actor_cover_pose const *entries, long actor_index, s_reference reference,
	s_actor_cover_marker const *source, bool alternate, s_path_node_position *pose_point_out,
	vector3f *direction_out, signed char *type_out, bool *available_out);

/* Makes the actor stay where it is. A moving vehicle in forward flight (steering mode 4) gets its present
   position as a point to pass through instead. */
bool __stdcall actor_hold_position(long actor_index);

/* Sets a direct point goal without a path sector. */
bool __fastcall actor_set_direct_point_goal(
	long actor_index, s_path_node_position const *point, long target_object_index, bool can_pass_through);

/* Makes a firing position the goal, of type 4, 5 or 6. scratch is a path search already made for this
   actor, or NULL to make a new one. */
bool __stdcall actor_set_firing_position_goal(
	long actor_index, short type, s_reference reference, byte *scratch, bool can_pass_through);

/* Estimates travel to a stop and travel while accelerating to top speed and then stopping. */
void __fastcall actor_estimate_braking_travel(
	long actor_index, real *stopping_distance, real *accelerate_and_stop_distance);

#endif
