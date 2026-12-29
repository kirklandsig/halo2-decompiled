/* The damage that an object's collision does to a breakable surface of the level. The physics code gathers
   these entries from the object's contacts and then tries to shatter the surfaces. */

#ifndef COLLISION_DAMAGE_ENTRY_H
#define COLLISION_DAMAGE_ENTRY_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "damage_report.h"
#include "layout_checks.h"

/* The fields before instance_index have the layout of a complete s_damage_event (damage_event.h).
   Physics copies the object's cluster and BSP together as one long. The contact material is a plain
   short that collision_damage_entry_initialize sets to NONE. The remaining fields identify the surface
   to shatter.
   An uninstanced level surface uses NONE for the instance. */
struct s_collision_damage_entry
{
	long definition_index;
	dword flags; /* k_damage_collision makes shattering depend on a fixed resistance limit */
	s_damage_owner owner;
	long owner_object_index;
	long ignored_object_index; /* NONE to exclude no object */
	long leaf_index; /* the colliding object's leaf */
	long cluster_and_bsp; /* the object's cluster in the low word and BSP in the high word */
	point3f position; /* both positions start at the contact point */
	point3f origin;
	vector3f direction; /* normalized contact normal, or the forward vector if it cannot be normalized */
	vector3f node_direction;
	real scale; /* 0 gives minimum damage, 1 gives the rolled amount */
	real feedback_scale; /* scales screen effects */
	real damage_multiplier;
	real distance;
	real distance_scale;
	bool in_shield_bypass_radius;
	byte unused_after_shield_bypass[3];
	vector3f cone_direction;
	real remaining_vitality; /* fraction of shield or body left */
	short material_index; /* contact material, initially NONE */
	short shot_identifier; /* damage_event_initialize sets this to NONE */
	void const *material_response;
	byte damage_kind; /* _damage_collision */
	byte unused_after_damage_kind[3];
	long instance_index;
	long breakable_index; /* bit in the structure's or instance's mask of intact surfaces */
	long surface_index;
};
CHECK_OFFSET(s_collision_damage_entry, owner, 8);
CHECK_OFFSET(s_collision_damage_entry, node_direction, 0x48);
CHECK_OFFSET(s_collision_damage_entry, material_index, 0x7c);
CHECK_OFFSET(s_collision_damage_entry, material_response, 0x80);
CHECK_OFFSET(s_collision_damage_entry, breakable_index, 0x8c);

/* Sets only the contact material to NONE and returns the entry. */
void *__fastcall collision_damage_entry_initialize(void *entry);

#endif
