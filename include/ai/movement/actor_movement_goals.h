/* Sets where an actor goes. It can hold still, pass through a point or head for cover, a firing position or a perch.
   Start at actor_set_point_goal. The goal for a prop, actor_set_prop_goal, is declared in slot_handler.h.
   A sector is a patch of walkable ground. A prop is an object or swarm the actor knows about.
   Repeating a point or firing position goal keeps its movement options and waits for the next path update.
   actor_estimate_braking_travel gives the distance to stop now or after accelerating to top speed. */

#ifndef ACTOR_MOVEMENT_GOALS_H
#define ACTOR_MOVEMENT_GOALS_H

#include "base_definitions.h"
#include "globals.h"
#include "path_point_positions.h"
#include "layout_checks.h"

/* The actor keeps the requested goal here, starting at s_actor_view::goal_type.
   goal_type is one of the _goal_ values in actor_path_movement.h and tells which union member holds the goal.
   Path planning resolves the goal to a destination before searching. */
struct s_actor_movement_goal
{
	short goal_type;
	bool can_pass_through;
	byte unknown03;
	real pass_through_speed; /* Zero skips the slowdown for a pass-through goal. */
	real speed_scale; /* Zero uses a scale of one. */
	union
	{
		s_path_node_position goal_target;
		s_reference firing_position_reference;
		long goal_prop_ref_index;
	};
	long goal_sector_index; /* NONE for a direct point. */
	real arrival_radius_override; /* Zero selects the usual arrival radius. */
	real prop_radius; /* How far short of the prop the route may end. */
	bool has_pass_direction;
	bool has_facing_override;
	byte unknown2a[2];
	vector3f goal_facing; /* Steering uses this for the pass direction or final facing. */
	long target_object_index; /* Object to ignore in the search, or NONE. */
	bool is_cover_goal;
};
CHECK_OFFSET(s_actor_movement_goal, goal_target, 0xc);
CHECK_OFFSET(s_actor_movement_goal, goal_sector_index, 0x1c);
CHECK_OFFSET(s_actor_movement_goal, goal_facing, 0x2c);
CHECK_OFFSET(s_actor_movement_goal, target_object_index, 0x38);
CHECK_SIZE(s_actor_movement_goal, 0x40);

struct s_firing_position_candidate_view;
struct s_path_search_state;
struct s_object_marker;

/* Return true if the actor accepts the point as its goal. Return false if path planning fails.
   Ground actors without a destination sector drop the goal and return false.
   A point within 0.1 units of the old point goal in the same sector keeps the old movement options.
   Reusing the goal can return true without a new path search. */
bool actor_set_point_goal(
	long actor_index, s_path_node_position const *point, long sector_index, long target_object_index,
	bool can_pass_through);

/* Return true if the actor sets a goal for the start of the cover or peek animation and claims the position.
   The returned pose point is where the actor takes cover or peeks, which can differ
   from where the animation starts. An actor already in place can keep its current point.
   If reference.block_or_type has k_dynamic_firing_position_flag, supply the cover marker
   at markers[reference.entry_index]. Otherwise markers may be NULL. Initialize available_out to false.
   A usable pose sets it to true before route planning, even if planning then fails.
   Only success writes the pose point, world facing and cover side (e_cover_side). */
bool __fastcall actor_set_cover_pose_goal(
	s_firing_position_candidate_view const *candidate, long actor_index, s_reference reference,
	s_object_marker const *markers, bool peek, s_path_node_position *pose_point_out,
	vector3f *direction_out, signed char *cover_side_out, bool *available_out);

/* Request a stop and return true if the path planner accepts the request.
   A moving vehicle in forward flight gets its present position as a point to pass through instead. */
bool __stdcall actor_hold_position(long actor_index);

/* Return true if the actor accepts a direct point goal.
   Use the flight route test without a sector, even for a ground actor.
   A point within 0.1 units of the current direct goal keeps its movement options.
   Reusing the goal can return true without a new path search. */
bool __fastcall actor_set_direct_point_goal(
	long actor_index, s_path_node_position const *point, long target_object_index, bool can_pass_through);

/* Return true if the actor accepts a firing position or perch as its goal.
   Use _goal_firing_position, _goal_direct_firing_position or _goal_perch from actor_path_movement.h.
   Pass the search that found the position, or NULL for a new route.
   Reusing the goal can return true without a new path search. When updating the same goal,
   discard the supplied search if path_exclusion_mask is positive. Its bits can exclude
   saved links or change how the route handles destructible obstacles. */
bool __stdcall actor_set_firing_position_goal(
	long actor_index, short goal_type, s_reference reference, s_path_search_state *search, bool can_pass_through);

/* Estimate stopping distance from forward speed and the distance to accelerate to top speed
   and then stop, both in world units. Either output may be NULL. Vehicles outside the strafing
   steering mode count as stationary. */
void __fastcall actor_estimate_braking_travel(
	long actor_index, real *stopping_distance, real *accelerate_and_stop_distance);

#endif
