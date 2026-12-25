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
bool __fastcall havok_component_unknown10_recent(s_havok_component const *component);

/* The caller passes the object's speed in impulse and the strongest world and object impulses in speed_b
   and speed_a. */
bool __fastcall havok_collision_apply_speed_damage(
	long object_index, point3f const *position, real speed_b, real speed_a, real impulse, bool use_owner,
	long owner_index);

/* The contact impulse in speed_b must exceed a quarter of the reference impulse in speed_a. */
bool __fastcall havok_collision_apply_transferred_damage(
	point3f const *position, long object_index, real impulse, long other_object_index, real speed_b,
	real speed_a);

#endif
