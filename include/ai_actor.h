/* The AI's view of an object: its tag, bounds, velocity and, for a unit, its weapons and grenade type.
   ai_object_get finds any object by index, such as a unit, a weapon or a vehicle.
   A separate view names two of the allowed behavior bits. They tell actors whether they may
   peek from cover or ram a target. */

#ifndef AI_ACTOR_H
#define AI_ACTOR_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "path_point_positions.h"
#include "slot_handler.h"
#include "unit_object_type.h"

/* The part of an object used by actor behaviors. The fields from unit_flags on belong to units. */
struct s_ai_object
{
	long definition_index;
	byte unknown004[0x19 - 0x4];
	byte ai_combat_flags; /* The k_combat_restriction_ flags in damage.h. Damage and scripts can restrict melee with bit 0 and block firing with bit 1. */
	byte unknown01a[0x30 - 0x1a];
	point3f bounds_center; /* Center of the object's bounding sphere. */
	byte unknown03c[0x88 - 0x3c];
	vector3f velocity;
	byte unknown094[0x134 - 0x94];
	dword unit_flags;
	byte unknown138[0x212 - 0x138];
	char current_weapon; /* Inventory slot, or NONE. */
	byte unknown213[0x218 - 0x213];
	long weapons[k_unit_weapon_slot_count]; /* Object indices, NONE for empty slots. */
	byte unknown228[0x23c - 0x228];
	char selected_grenade_type; /* Selects the character's throwing and drop settings, or NONE. */
	byte unknown23d[0x34c - 0x23d];
	byte airborne_ticks; /* On a vehicle, a positive count stops a nonflying actor from starting a boost. */
	byte unknown34d[0x350 - 0x34d];
};

/* One entry in g_object_headers, with a pointer to the object data. */
struct s_ai_object_header
{
	byte unknown00[8];
	s_ai_object *object;
};

/* g_actor_behavior_allowed_types holds one bit per behavior. Peek is bit 12 in the second
   dword and ram is bit 19 in the third. */
struct s_slot_type_bits
{
	dword word0;
	dword : 12;
	dword can_peek : 1;
	dword : 19;
	dword : 19;
	dword can_ram : 1;
	dword : 12;
};

#define SLOT_TYPE_BITS ((s_slot_type_bits *)g_actor_behavior_allowed_types)

// Returns the object in a live slot. The lookup skips the generation check.
inline s_ai_object *ai_object_get(long object_index)
{
	return ((s_ai_object_header *)g_object_headers->data)[object_index & k_record_pool_index_mask].object;
}

#endif
