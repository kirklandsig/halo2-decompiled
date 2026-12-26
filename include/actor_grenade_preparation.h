/* A clear grenade trajectory gives the actor one second to request the throw.
   Each successful recheck renews that time. An accepted request clears the timer. */

#ifndef ACTOR_GRENADE_PREPARATION_H
#define ACTOR_GRENADE_PREPARATION_H

struct s_path_node_position;
union point3f;

/* Find a clear low arc from the actor's head. Test the first 90 percent of flight time.
   Obstacle traces ignore target_vehicle_index, or all vehicles if the thrower is riding.
   A separate test checks each segment for friendly bipeds.
   On success save the throw and return true. With tracks_target the actor can aim again
   at the tracked object before release. Failure leaves the plan unchanged. */
bool __stdcall actor_prepare_grenade_throw(
	s_path_node_position const *target_point, long actor_index, long prop_ref_index, long target_vehicle_index,
	bool tracks_target);

/* Returns true for a nonhostile clump member, including the thrower, inside the larger radius. Any player
   unit in that radius also counts if the actor is friendly to the player team. If supplied, enemy_count
   receives the number of hostile clump members inside enemy_radius, even when a friend was found. */
bool __fastcall actor_has_friend_near_point(
	long actor_index, point3f const *point, real enemy_radius, real friend_radius, short *enemy_count);

/* Plans a throw at the point. Returns true after saving it and starting a one-second attempt timer.
   The first 90 percent of the flight time must be clear of obstacles and friendly bipeds. The actor
   needs a clump, a throw animation and a safe blast area. The point must be in range and
   horizontally ahead or to either side. Use NONE for a throw without a prop. With tracks_target the
   actor tries to update its aim from the prop's position at release. */
bool __fastcall actor_plan_grenade_throw(
	long actor_index, s_path_node_position const *target_point, long prop_ref_index, bool tracks_target);

/* Tries the saved throw again. Returns false without trying if an animation blocks a new action or the unit
   has recent body damage. */
bool __fastcall actor_refresh_grenade_throw(long actor_index);

#endif
