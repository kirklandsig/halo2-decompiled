/* A collision can break a level surface, hurt the moving object or transfer damage to the object it strikes.
   physlib_component_apply_collision_damage scans an object's contacts and calls these functions. One of them tells
   whether an earlier impact still counts, since that can add to the damage. */

#ifndef IMPACT_DAMAGE_EVENTS_H
#define IMPACT_DAMAGE_EVENTS_H

#include "base_definitions.h"

struct s_collision_damage_entry;
struct s_physlib_component;
union point3f;

/* Fills entry for a shatter test (breakable_surface_try_shatter) and returns true if the breakable surface
   contact's impulse exceeds 0.4. Otherwise it leaves entry alone and returns false.
   The caller must select a breakable surface contact on the object's component. The impulse is per unit of mass:
   the component divides the solver's impulse magnitude (zero if nonfinite) by the body's mass or by one if the body
   is lighter. */
bool __fastcall physlib_collision_build_surface_damage(
	long object_index, long contact_index, s_collision_damage_entry *entry);

/* True if fewer than 0.35 seconds, rounded to ticks, have passed since last_impact_time.
   Damage can shorten the interval to this tick. A new impact restarts it. */
bool __fastcall physlib_component_last_impact_is_recent(s_physlib_component const *component);

/* Damages the moving object at position for its own hard contact and returns true if it sends a damage event.
   world_impulse comes from its strongest contact with the level or a fixed or keyframed body. A keyframed body
   follows prescribed motion. object_impulse comes from its strongest contact with a movable object whose tag lets it
   deal collision damage. Both are per unit of the total mass of the object's bodies, each counted as at least one.
   The larger sets the damage within the limits in the object's tag. The object needs a component and either speed
   above 4 world units per second or a recent impact. The caller has already added the speed of a recent impact to
   all three numbers. Lunging bipeds are exempt.
   The damage owner gets credit for the harm. use_striker_owner selects that of striker_index instead of the
   object's own. */
bool __fastcall physlib_collision_apply_speed_damage(
	long object_index, point3f const *position, real world_impulse, real object_impulse, real speed,
	bool use_striker_owner, long striker_index);

/* Transfers collision damage from striker_index to target_index and returns true if it sends a damage event, which
   credits the striker's damage owner. The force follows from the larger impulse and the striker's share of the speed.
   The target's tag sets the force limits and the damage between them.
   contact_impulse must exceed a quarter of world_impulse, and one of the objects must reach 1.5 world units per
   second. A lunging biped on either side blocks the transfer.
   The striker can be the object whose contacts the caller scans or a movable object that hits it. The caller has
   added the scanned object's recent impact speed to both impulses. When the scanned object strikes a fixed or
   keyframed target, world_impulse is the strongest up to that contact. Otherwise it is the strongest of all.
   A recent impact of the striker adds to its speed and, for the force only, to a larger impulse of at least 0.001.
   Vehicles can stun bipeds. position goes unused. */
bool __fastcall physlib_collision_apply_transferred_damage(
	point3f const *position, long target_index, real target_speed, long striker_index, real contact_impulse,
	real world_impulse);

#endif
