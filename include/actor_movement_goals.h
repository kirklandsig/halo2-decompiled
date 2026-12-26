#ifndef ACTOR_MOVEMENT_GOALS_H
#define ACTOR_MOVEMENT_GOALS_H

#include "base_definitions.h"

/* This interface gives an actor a point to move to. */

#include "path_point_positions.h"
#include "layout_checks.h"

// One record in g_ai_dynamic_firing_points.
struct s_dynamic_firing_points_view
{
	short salt;
	short type;
	byte unknown04[8];
	s_path_node_position point;
	byte unknown1c[0x34 - 0x1c];
	long sector;
	byte unknown38[0x484 - 0x38];
};
CHECK_SIZE(s_dynamic_firing_points_view, 0x484);
CHECK_OFFSET(s_dynamic_firing_points_view, point, 0xc);
CHECK_OFFSET(s_dynamic_firing_points_view, sector, 0x34);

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
	s_actor_cover_pose const *pose, long actor_index, s_reference reference,
	s_actor_cover_marker const *markers, bool peek, s_path_node_position *pose_point_out,
	vector3f *direction_out, signed char *type_out, bool *available_out);

/* Makes the actor stay where it is. A moving vehicle in forward flight gets its present
   position as a point to pass through instead. */
bool __stdcall actor_hold_position(long actor_index);

/* Sets a direct point goal without a path sector. */
bool __fastcall actor_set_direct_point_goal(
	long actor_index, s_path_node_position const *point, long target_object_index, bool can_pass_through);

// Pass the search that found the position, or NULL to plan a new route.
bool __stdcall actor_set_firing_position_goal(
	long actor_index, short goal_type, s_reference reference, byte *search, bool can_pass_through);

/* Estimates travel to a stop and travel while accelerating to top speed and then stopping. */
void __fastcall actor_estimate_braking_travel(
	long actor_index, real *stopping_distance, real *accelerate_and_stop_distance);

#endif
