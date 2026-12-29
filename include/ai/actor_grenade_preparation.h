/* Plans grenade throws and checks for friends near the blast from a grenade or weapon shot.
   A clear grenade trajectory gives the actor one second to request the throw.
   Each successful recheck renews that time. An accepted request clears the timer. */

#ifndef ACTOR_GRENADE_PREPARATION_H
#define ACTOR_GRENADE_PREPARATION_H

struct s_path_node_position;
union point3f;

/* Returns true if the actor saves a throw from its head and starts the one-second timer.
   Failure leaves the plan unchanged. The solver tries a low arc or aims straight without gravity.
   Obstacle traces cover the first 90 percent of flight time. Each excludes target_vehicle_index.
   Riding also excludes all vehicles. Only clear segments get a separate test against up to 32
   friendly bipeds on foot plus eligible player bipeds outside the actor's vehicle.

   At release the actor tries to adjust the launch even without tracking. With tracks_target
   and a reference to a noticed prop (a shared record of an object or swarm), it first tries
   a destination 0.2 units above the prop's path point. The new point must pass a blast safety
   check. If the adjustment fails, the actor keeps the prepared direction and speed.
   On foot it can still turn a backward throw sideways before release. */
bool __stdcall actor_prepare_grenade_throw(
	s_path_node_position const *target_point, long actor_index, long prop_ref_index, long target_vehicle_index,
	bool tracks_target);

/* Returns true if a nonhostile unit lies near point. The test uses the larger of enemy_radius and
   friend_radius, called the larger radius here. The thrower can count.
   A clump groups nearby teammates. The search skips members without units and clumps centered
   at least 6 units beyond the larger radius. Inactive AI skips all clumps. If supplied,
   enemy_count receives the number of hostile clump units inside enemy_radius even when the
   search finds a friend. If it finds none and the player team is nonhostile, a separate
   check tests the center of each player unit's bounds against the larger radius. */
bool __fastcall actor_has_friend_near_point(
	long actor_index, point3f const *point, real enemy_radius, real friend_radius, short *enemy_count);

/* Returns true if the actor saves a throw and starts a one-second attempt timer. It needs a clump,
   a throw animation, a safe blast area and a trajectory that passes actor_prepare_grenade_throw.
   The point must lie strictly within range and at least 0.0001 units away horizontally.
   It can be in front of the actor or directly to either side, but not behind.
   prop_ref_index is NONE or the actor's reference to a live enemy it
   perceives, has just lost or must still check. */
bool __fastcall actor_plan_grenade_throw(
	long actor_index, s_path_node_position const *target_point, long prop_ref_index, bool tracks_target);

/* Return true if the actor can plan the saved throw again and renew its one-second attempt timer.
   Return false without replanning if an animation blocks a new action or the unit's recorded
   recent body damage is nonzero. */
bool __fastcall actor_refresh_grenade_throw(long actor_index);

#endif
