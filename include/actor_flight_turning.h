/* How fast a flying actor may turn: the yaw and pitch toward a wanted direction, limited by the
   character's settings for its vehicle, and the choice of a facing for an actor that hovers. */

#ifndef ACTOR_FLIGHT_TURNING_H
#define ACTOR_FLIGHT_TURNING_H

#include "base_definitions.h"

// Both types of flight increase the turn scale as horizontal distance falls.
#define k_minimum_flight_turn_scale 0.05f
#define k_minimum_flight_turn_distance_squared 0.001f

union vector3f;

/* The vehicle limits both yaw and pitch to maximum_yaw (default 90 degrees) and their change
   to maximum_yaw_change (default 360 degrees). turn_scale applies when starting or tightening a turn. */
void __fastcall actor_flight_turn_toward(
	long actor_index, long object_index, vector3f const *current_facing, vector3f const *desired_direction,
	real turn_scale, vector3f *facing_out);

/* Turns toward a level heading: the facing the movement goal asks for, else the aim the actor keeps while
   it moves, else fallback_direction, which may be NULL, else its own facing. */
void __fastcall actor_flight_choose_facing(
	long actor_index, long object_index, vector3f const *current_facing, vector3f const *fallback_direction,
	vector3f *facing_out);

#endif
