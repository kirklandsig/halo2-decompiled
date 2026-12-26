/* A collision can break a level surface, hurt the moving object or transfer damage to the object it strikes. */

#ifndef IMPACT_DAMAGE_EVENTS_H
#define IMPACT_DAMAGE_EVENTS_H

#include "base_definitions.h"

struct s_collision_damage_entry;
struct s_havok_component;
union point3f;

/* Looks up a contact on the object's component. Above 0.4 impulse, fills entry with the hit and
   surface for a later shatter test and returns true. Otherwise leaves entry alone and returns false. */
bool __fastcall havok_collision_build_surface_damage(
	long object_index, long contact_index, s_collision_damage_entry *entry);

/* True if the ticks since the last impact fall below the tick count for 0.35 seconds. */
bool __fastcall havok_component_last_impact_is_recent(s_havok_component const *component);

/* Returns true if damage was applied at position. The target needs a component and either speed above
   4 or a recent impact. The stronger impulse must pass the target's damage limits and eligibility test.
   use_owner credits owner_index instead of the target. */
bool __fastcall havok_collision_apply_speed_damage(
	long object_index, point3f const *position, real world_impulse, real object_impulse, real speed, bool use_owner,
	long owner_index);

/* Returns true if the other object deals damage to object_index. The contact impulse must exceed a
   quarter of the reference impulse. At least one speed (the target's speed or the striker's adjusted
   speed) must reach 1.5. The pair and scaled force must qualify. This hit ignores position. */
bool __fastcall havok_collision_apply_transferred_damage(
	point3f const *position, long object_index, real speed, long other_object_index, real contact_impulse,
	real reference_impulse);

#endif
