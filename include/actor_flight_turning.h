/* How fast a flying actor may turn: the yaw and pitch toward a wanted direction, limited by the
   character's settings for its vehicle, and the choice of a facing for an actor that hovers. */

#ifndef ACTOR_FLIGHT_TURNING_H
#define ACTOR_FLIGHT_TURNING_H

#include "base_definitions.h"

union vector3f;

/* Each step limits yaw and pitch to max_turn_angle (default 90 degrees), then limits their change to
   max_turn_change (default 360 degrees). turn_scale scales that change limit when starting or
   increasing a turn. */
void __fastcall actor_flight_turn_toward(
	long actor_index, long object_index, vector3f const *current_facing, vector3f const *desired_direction,
	real turn_scale, vector3f *facing_out);

/* Turns toward a level heading: the facing the movement goal asks for, else the aim the actor keeps while
   it moves, else fallback_direction, which may be NULL, else its own facing. */
void __fastcall actor_flight_choose_facing(
	long actor_index, long object_index, vector3f const *current_facing, vector3f const *fallback_direction,
	vector3f *facing_out);

#endif
