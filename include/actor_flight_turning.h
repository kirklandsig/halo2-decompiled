/* A flying actor limits each turn in yaw and pitch. A hovering actor can face away from its path. */

#ifndef ACTOR_FLIGHT_TURNING_H
#define ACTOR_FLIGHT_TURNING_H

#include "base_definitions.h"

/* Both types of flight increase the turn scale as horizontal distance falls. */
#define k_minimum_flight_turn_scale 0.05f
#define k_minimum_flight_turn_distance_squared 0.001f

union vector3f;

/* Limit yaw and pitch by maximum_yaw (default 90 degrees) and their change by maximum_yaw_change
   (default 360 degrees). turn_scale limits the change when starting or tightening a turn. If either
   direction has no horizontal heading, keep the actor's facing and clear both angles. */
void __fastcall actor_flight_turn_toward(
	long actor_index, long object_index, vector3f const *current_facing, vector3f const *desired_direction,
	real turn_scale, vector3f *facing_out);

/* Turn toward the first available heading from the movement goal, the actor's aim while moving,
   fallback_direction (if supplied) or the actor's own facing. */
void __fastcall actor_flight_choose_facing(
	long actor_index, long object_index, vector3f const *current_facing, vector3f const *fallback_direction,
	vector3f *facing_out);

#endif
