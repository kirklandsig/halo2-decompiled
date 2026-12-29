/* Checks an intended grenade throw for obstacles and friendly bipeds. */

#ifndef AI_PROJECTILE_CLEARANCE_H
#define AI_PROJECTILE_CLEARANCE_H

#include "base_definitions.h"
#include "real_math_types.h"

enum { k_maximum_friendly_fire_capsules = 32 };

/* A capsule around a friendly biped for checking shots and grenade throws.
   The shot check skips the excluded object's capsules. The grenade check makes no such exception.
   ai_collect_friendly_fire_capsules collects up to 32 bipeds on foot. First it includes other members
   of the actor's clump (actors that share targets), then nonhostile bipeds the actor perceives with
   body vitality left.
   If the player team is nonhostile, the collector also adds player bipeds outside
   the actor's vehicle, even beyond that limit.
   Each capsule's axis runs straight up from center. An axis of length zero makes a sphere. */
struct s_ai_capsule_view
{
	byte is_sphere;
	byte unknown01[3];
	point3f center;
	vector3f axis; /* From the center of the lower end to that of the upper, in world units. */
	long prop_ref_index; /* Reference to the biped's prop (known-object record), or NONE. Always NONE for capsules collected from the clump's member list. */
	long object_index;
	real radius; /* Collision radius plus 0.15 world units for friendly fire. */
};

/* Return true if the first 90 percent of the flight clears obstacles and friendly capsules.
   Follow the arc in straight steps of at most 0.2 seconds. Trace each step for obstacles and test it
   separately against the capsules. Only the traces honor ignored_object_index and ignore_vehicles.
   Give flight_time in seconds, velocity in world units per second and signed vertical gravity
   in world units per second squared. Negative gravity bends the throw downward. */
bool __fastcall ai_projectile_path_is_clear(
	long actor_index, point3f const *origin, vector3f const *velocity, real flight_time, real gravity,
	long ignored_object_index, bool ignore_vehicles);

#endif
