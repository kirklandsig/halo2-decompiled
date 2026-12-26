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

/* Returns true if it sends a damage event at position. The target needs a component and either speed
   above 4 world units per second or a recent impact. A lunging biped is exempt. The stronger of the
   adjusted world and movable-object impulses sets the damage scale within the target's limits.
   use_owner credits the damage owner of owner_index instead of the target's damage owner. */
bool __fastcall havok_collision_apply_speed_damage(
	long object_index, point3f const *position, real world_impulse, real object_impulse, real speed, bool use_owner,
	long owner_index);

/* Returns true if it sends a damage event to object_index credited to the striker. The contact impulse
   must exceed a quarter of the strongest world impulse supplied by the caller. Either target_speed or
   the striker's adjusted speed must reach 1.5 world units per second. A lunging biped on either side
   prevents transfer. The target sets the force limits. position goes unused. */
bool __fastcall havok_collision_apply_transferred_damage(
	point3f const *position, long object_index, real target_speed, long striker_index, real contact_impulse,
	real world_impulse);

#endif
