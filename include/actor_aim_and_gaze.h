/* An actor can watch one thing while aiming at another. Its path, targets and nearby activity all help it
   choose where to look. */

#ifndef ACTOR_AIM_AND_GAZE_H
#define ACTOR_AIM_AND_GAZE_H

#include "base_definitions.h"

struct s_actor_direction_specification;
union vector3f;
union point3f;

/* True while aiming on request at the current target, either directly or through its prop reference. */
bool __fastcall actor_is_aiming_at_target(long actor_index);

/* True for a gaze request naming the target or its prop. Default gaze follows the aim test from alert state 3
   onward. */
bool __fastcall actor_is_looking_at_target(long actor_index);

/* Rates a prop for idle glances. Motion and gunfire can draw attention even when sharing a vehicle index,
   including NONE, cancels the base score. Distant and untracked props get the same discount. */
real __fastcall actor_score_prop_interest(long actor_index, long prop_ref_index);

/* Returns true if the request yields a direction. Point targets use the weapon solution when aiming and a
   line from the head when looking. Only a successful point solution with both optional outputs supplied sets
   has_target_point and writes aim_position. Otherwise both stay untouched. */
bool __fastcall actor_resolve_direction(
	long actor_index, s_actor_direction_specification *specification, bool aiming, vector3f *direction,
	bool *has_target_point, point3f *aim_position);

/* Saves a direction for steering when aiming on the move or firing. An aim along the path reverts to default
   when the path ends. */
void __fastcall actor_update_movement_aim(long actor_index);

/* Chooses facing, aim and gaze for the unit. A shot can take precedence over the requested aim, and an actor
   peeking from cover may leave its pose to follow the target. */
void __fastcall actor_update_looking(long actor_index);

#endif
