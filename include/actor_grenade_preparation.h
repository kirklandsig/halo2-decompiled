/* Plans grenade throws and checks for friends near the blast from a grenade or weapon shot.
   A clear grenade trajectory gives the actor one second to request the throw.
   Each successful recheck renews that time. An accepted request clears the timer. */

#ifndef ACTOR_GRENADE_PREPARATION_H
#define ACTOR_GRENADE_PREPARATION_H

struct s_path_node_position;
union point3f;

/* Return true if the actor finds a clear trajectory from its head and saves the throw.
   Request the low arc for a ballistic throw. A throw without gravity uses straight aim.
   Test the first 90 percent of flight time.
   Obstacle traces ignore target_vehicle_index, or all vehicles if the thrower is riding.
   A separate test checks each segment for friendly bipeds.
   With tracks_target the actor can aim again at the tracked object before release.
   Failure leaves the plan unchanged. */
bool __stdcall actor_prepare_grenade_throw(
	s_path_node_position const *target_point, long actor_index, long prop_ref_index, long target_vehicle_index,
	bool tracks_target);

/* Return true if a nonhostile clump member or a friendly player unit is inside the larger radius.
   A clump is a group of nearby actors on the same team. The thrower itself can count.
   Both friend and enemy checks skip clumps centered 6 or more units beyond the larger radius.
   The separate player check counts any player unit in that radius unless the player team is hostile.
   If supplied, enemy_count receives the number of hostile clump members inside enemy_radius,
   even when the check finds a friend. */
bool __fastcall actor_has_friend_near_point(
	long actor_index, point3f const *point, real enemy_radius, real friend_radius, short *enemy_count);

/* Return true if the actor saves a throw at the point and starts a one-second attempt timer.
   The first 90 percent of the flight time must be clear of obstacles and friendly bipeds. The actor
   needs a clump, a throw animation and a safe blast area. The point must be in range and
   horizontally ahead or to either side. A prop is a shared record of a known object or swarm.
   Pass the index of the actor's reference to that prop in prop_ref_index, or NONE for a
   throw without a prop. A supplied prop must represent a live enemy the actor perceives,
   has just lost or still needs to check at its last known position.
   With tracks_target the actor tries to update its aim from the prop's position at release. */
bool __fastcall actor_plan_grenade_throw(
	long actor_index, s_path_node_position const *target_point, long prop_ref_index, bool tracks_target);

/* Return true if the actor can plan the saved throw again and renew its one-second attempt timer.
   Return false without replanning if an animation blocks a new action or the unit's recorded
   recent body damage is nonzero. */
bool __fastcall actor_refresh_grenade_throw(long actor_index);

#endif
