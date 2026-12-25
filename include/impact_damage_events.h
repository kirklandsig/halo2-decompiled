/* Collisions can break level surfaces and damage objects. */

#ifndef IMPACT_DAMAGE_EVENTS_H
#define IMPACT_DAMAGE_EVENTS_H

#include "base_definitions.h"

struct s_collision_damage_entry;
struct s_havok_component;
union point3f;

bool __fastcall havok_collision_build_surface_damage(
	long object_index, long contact_index, s_collision_damage_entry *entry);

/* The last impact contributes extra speed for 0.35 seconds, rounded to whole ticks. */
bool __fastcall havok_component_last_impact_is_recent(s_havok_component const *component);

/* The stronger world or object impulse scales the damage once the speed test passes. */
bool __fastcall havok_collision_apply_speed_damage(
	long object_index, point3f const *position, real world_impulse, real object_impulse, real speed, bool use_owner,
	long owner_index);

/* The contact impulse must exceed a quarter of the reference impulse. */
bool __fastcall havok_collision_apply_transferred_damage(
	point3f const *position, long object_index, real speed, long other_object_index, real contact_impulse,
	real reference_impulse);

#endif
