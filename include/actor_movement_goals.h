#ifndef ACTOR_MOVEMENT_GOALS_H
#define ACTOR_MOVEMENT_GOALS_H

#include "base_definitions.h"

/* This interface gives an actor a point to move to. */

#include "path_point_positions.h"

/* target_index is the path sector, required unless the actor flies. unknown is the target object
   or NONE. unknown2 permits passing through the point. An unchanged goal returns true without
   checking the route again unless a path update is due. */
bool actor_set_point_goal(long actor_index, s_path_node_position const *point, long target_index, long unknown, bool unknown2);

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

/* Makes a point the goal that the actor reaches directly, without a path sector. target_index is the
   object it goes to or NONE, and unknown lets it pass through the point. */
bool __fastcall actor_set_direct_point_goal(
	long actor_index, s_path_node_position const *point, long target_index, bool unknown);

/* Makes a firing position the goal, of type 4, 5 or 6. scratch is a path search already made for this
   actor, or NULL to make a new one. unknown lets the actor pass through the position. */
bool __stdcall actor_set_firing_position_goal(
	long actor_index, short type, s_reference reference, byte *scratch, bool unknown);

/* Estimates travel to a stop and travel while accelerating to top speed and then stopping. */
void __fastcall actor_estimate_braking_travel(
	long actor_index, real *stopping_distance, real *round_trip_distance);

#endif
