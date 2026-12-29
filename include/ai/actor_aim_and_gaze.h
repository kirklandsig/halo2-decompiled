/* Where an actor points its weapon and where it looks. It can watch one thing while aiming at another. Its path,
   targets and nearby activity all help it choose. Start at actor_update_looking, which decides facing, aim and
   gaze together. The other functions tell whether the actor aims or looks at its target, rate how much a prop
   draws its attention, turn a request into a direction, save a direction for steering and find the point it
   aims from. */

#ifndef ACTOR_AIM_AND_GAZE_H
#define ACTOR_AIM_AND_GAZE_H

#include "base_definitions.h"

struct s_actor_direction_specification;
union vector3f;
union point3f;

/* Returns true if the actor is aiming and its aim request names the target or the target's prop. A prop represents
   an object or swarm known to the actor's group. The test checks the aiming flag and the request.
   The result can be true even for an actor without a target. */
bool __fastcall actor_is_aiming_at_target(long actor_index);

/* Returns true if the actor's gaze request names the target or its prop. With the default gaze, which makes no
   request, returns the result of actor_is_aiming_at_target if the actor's alert state is k_alert_fast_notice or
   higher, otherwise false. */
bool __fastcall actor_is_looking_at_target(long actor_index);

/* Scores how much a prop draws the actor's attention. The caller stores the score as the interest of a tracked
   prop, and nothing in the source reads it from there. The base score depends on whether the prop is hostile or a
   body. It is dropped for the actor's own vehicle and for a prop with the same vehicle index as the actor, even if
   both are NONE. The bonuses for motion and gunfire still count then. Distant and untracked props get the same
   discount. */
real __fastcall actor_score_prop_interest(long actor_index, long prop_ref_index);

/* Turns a request to aim or look into a unit vector in direction. Returns true if the request yields one.
   specification holds a direction type (_actor_direction_path and the rest in actor_datum.h) and the index,
   point or vector that goes with it. aiming is true for the weapon and false for the gaze.
   Aim at a point takes the weapon's own solution or, if there is none, a straight line from the aim origin.
   Gaze and unarmed aim use a line from the head.
   has_target_point and aim_position are optional. If both are supplied and the actor aims or looks at a point,
   success sets the first and writes that point to the second. Otherwise both stay untouched. */
bool __fastcall actor_resolve_direction(
	long actor_index, s_actor_direction_specification *specification, bool aiming, vector3f *direction,
	bool *has_target_point, point3f *aim_position);

/* Saves a direction for steering when aiming on the move or firing. An aim along the path reverts to default
   when the path ends, leaving the saved direction and its validity flag alone. */
void __fastcall actor_update_movement_aim(long actor_index);

/* Chooses facing, aim and gaze for the unit. A shot can take precedence over the requested aim, and an actor
   peeking from cover may leave its pose to follow the target. */
void __fastcall actor_update_looking(long actor_index);

/* Writes the point the actor aims from to position. For a gunner, weapon_holder_index names the unit
   that holds the weapon. The actor uses that weapon's muzzle, falling back to its own unit's viewpoint.
   Without a holder it uses its own unit's muzzle or the head position last recorded by the actor. */
void __fastcall actor_get_aim_origin(long actor_index, point3f *position);

#endif
