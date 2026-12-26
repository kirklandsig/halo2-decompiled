/* A flying actor limits each turn in yaw and pitch. A hovering actor can face away from its path. */

#ifndef ACTOR_FLIGHT_TURNING_H
#define ACTOR_FLIGHT_TURNING_H

#include "base_definitions.h"

/* Both forward flight routines use inverse squared horizontal distance unless the actor overrides the scale. */
#define k_minimum_flight_turn_scale 0.05f
#define k_minimum_flight_turn_distance_squared 0.001f

union vector3f;

/* Turn from current_facing toward desired_direction and write the result to facing_out.
   The character must have a vehicle entry for the object. maximum_yaw limits both yaw and pitch
   (default 90 degrees). maximum_yaw_change limits their change per tick (default 360 degrees).
   turn_scale limits the change when starting or tightening a turn. If either direction has no
   horizontal heading, keep the actor's facing and clear both angles. */
void __fastcall actor_flight_turn_toward(
	long actor_index, long object_index, vector3f const *current_facing, vector3f const *desired_direction,
	real turn_scale, vector3f *facing_out);

/* Choose the goal facing, movement aim, optional fallback_direction or actor's facing, in that order.
   Turn toward its horizontal heading. If that vanishes, use the actor's facing.
   Uses actor_flight_turn_toward and requires the same vehicle entry. */
void __fastcall actor_flight_choose_facing(
	long actor_index, long object_index, vector3f const *current_facing, vector3f const *fallback_direction,
	vector3f *facing_out);

#endif
