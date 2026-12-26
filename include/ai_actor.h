/* Actors read their unit's equipment and movement through its object header.
   The allowed behavior bits tell them whether they may peek from cover or ram a target. */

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
	byte attack_restrictions;
	byte unknown01a[0x30 - 0x1a];
	point3f position;
	byte unknown03c[0x88 - 0x3c];
	vector3f velocity;
	byte unknown094[0x134 - 0x94];
	dword unit_flags;
	byte unknown138[0x212 - 0x138];
	char current_weapon; /* Inventory slot, or NONE. */
	byte unknown213[0x218 - 0x213];
	long weapons[k_unit_weapon_slot_count]; /* Object indices, NONE for empty slots. */
	byte unknown228[0x23c - 0x228];
	char selected_grenade_type; /* Used when choosing grenade drops. */
	byte unknown23d[0x34c - 0x23d];
	byte airborne_ticks; /* A ground vehicle cannot start boosting while this is positive. */
	byte unknown34d[0x350 - 0x34d];
};

/* One entry in g_object_headers, with a pointer to the object data. */
struct s_ai_object_header
{
	byte unknown00[8];
	s_ai_object *object;
};

/* g_actor_behavior_allowed_types holds one bit per behavior. Peek is bit 12 in the second
   word and ram is bit 19 in the third. */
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

inline s_ai_object *ai_object_get(long object_index)
{
	return ((s_ai_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

#endif
