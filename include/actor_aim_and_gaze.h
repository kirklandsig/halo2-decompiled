/* An actor can watch one thing while aiming at another. Its path, targets and nearby activity all help it
   choose where to look. */

#ifndef ACTOR_AIM_AND_GAZE_H
#define ACTOR_AIM_AND_GAZE_H

#include "base_definitions.h"

struct s_actor_direction_specification;
union vector3f;
union point3f;

/* True while aiming on a request naming the target or matching its prop reference. Neither test requires
   the actor to have a target. A prop represents an object or swarm known to the actor's group. */
bool __fastcall actor_is_aiming_at_target(long actor_index);

/* True for a gaze request naming the target or its prop. Default gaze follows the aim test at
   k_alert_fast_notice or above. */
bool __fastcall actor_is_looking_at_target(long actor_index);

/* Rates a prop for idle glances. Motion and gunfire can draw attention even when sharing a vehicle index,
   including NONE, cancels the base score. Distant and untracked props get the same discount. */
real __fastcall actor_score_prop_interest(long actor_index, long prop_ref_index);

/* Returns true if the request yields a direction. For a point, try the weapon solution, then a straight line
   from the aim origin. Gaze and unarmed aim use a line from the head. Only a successful point solution with
   both optional outputs supplied sets has_target_point and writes aim_position. Otherwise both stay untouched. */
bool __fastcall actor_resolve_direction(
	long actor_index, s_actor_direction_specification *specification, bool aiming, vector3f *direction,
	bool *has_target_point, point3f *aim_position);

/* Saves a direction for steering when aiming on the move or firing. An aim along the path reverts to default
   when the path ends, leaving the saved direction and its validity flag alone. */
void __fastcall actor_update_movement_aim(long actor_index);

/* Chooses facing, aim and gaze for the unit. A shot can take precedence over the requested aim, and an actor
   peeking from cover may leave its pose to follow the target. */
void __fastcall actor_update_looking(long actor_index);

/* Writes the point the actor aims from to position. When weapon_holder_index is set, it uses the weapon
   holder's muzzle, falling back to the unit's eyes. Otherwise it uses the unit's own muzzle or the head
   position last recorded by the actor. */
void __fastcall actor_get_aim_origin(long actor_index, point3f *position);

#endif
