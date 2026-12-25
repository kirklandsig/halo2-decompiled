/* Decides where an actor points its weapon and where it looks. */

#ifndef ACTOR_AIM_AND_GAZE_H
#define ACTOR_AIM_AND_GAZE_H

#include "base_definitions.h"

struct s_actor_direction_specification;
union vector3f;
union point3f;

/* Tells whether the actor aims at its current target, named either as the target or by its prop. */
bool __fastcall actor_is_aiming_at_target(long actor_index);

/* Mode 0 counts as looking at the target only at alert state 3 or higher and while aiming at it. Mode 1
   never counts. Mode 2 checks the requested target or prop. */
bool __fastcall actor_is_looking_at_target(long actor_index);

real __fastcall actor_score_prop_interest(long actor_index, long prop_ref_index);
bool __fastcall actor_resolve_direction(
	long actor_index, s_actor_direction_specification *specification, bool aiming, vector3f *direction,
	bool *has_target_point, point3f *aim_position);

/* Sets the aim that the actor keeps while it moves, in aiming modes 3 and 4. An aim along the movement
   ends with the path. */
void __fastcall actor_update_movement_aim(long actor_index);

/* Chooses aim and gaze for the unit. */
void __fastcall actor_update_looking(long actor_index);

#endif
