/* A collision can break a level surface, hurt the moving object or transfer damage to the object it strikes. */

#ifndef IMPACT_DAMAGE_EVENTS_H
#define IMPACT_DAMAGE_EVENTS_H

#include "base_definitions.h"

struct s_collision_damage_entry;
struct s_havok_component;
union point3f;

/* Fills entry for a later shatter test and returns true if the contact's impulse exceeds 0.4. Otherwise
   leaves entry alone and returns false. The caller selects a contact with a breakable surface on the
   object's component. The component stores the solver's impulse divided by the body's mass, or by one
   for a lighter body. */
bool __fastcall havok_collision_build_surface_damage(
	long object_index, long contact_index, s_collision_damage_entry *entry);

/* True if the ticks since the last impact fall below the tick count for 0.35 seconds. */
bool __fastcall havok_component_last_impact_is_recent(s_havok_component const *component);

/* Applies collision damage to object_index at position for a hard contact and returns true if it sends a
   damage event. The target needs a component and either speed above 4 world units per second or a recent
   impact. A lunging biped is exempt. The larger of world_impulse and object_impulse (the impulses against
   the world and movable objects) sets the damage scale within the target's limits.
   use_striker_owner credits the damage owner of striker_index instead of the target's damage owner. */
bool __fastcall havok_collision_apply_speed_damage(
	long object_index, point3f const *position, real world_impulse, real object_impulse, real speed,
	bool use_striker_owner, long striker_index);

/* Transfers collision damage from striker_index to object_index, credited to the striker's damage owner,
   and returns true if it sends a damage event. contact_impulse must exceed a quarter of world_impulse, the
   strongest world impulse supplied by the caller. Either target_speed or the striker's speed must reach
   1.5 world units per second. A recent impact adds its recorded speed to the striker's speed.
   It also increases the larger of contact_impulse and world_impulse if that impulse reaches 0.001.
   A lunging biped on either side prevents transfer. The target sets the force limits.
   A vehicle that transfers damage to a biped stuns it. position goes unused. */
bool __fastcall havok_collision_apply_transferred_damage(
	point3f const *position, long object_index, real target_speed, long striker_index, real contact_impulse,
	real world_impulse);

#endif
