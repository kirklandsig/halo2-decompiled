#ifndef UNIT_HIT_H
#define UNIT_HIT_H
/* What a unit's melee attack hit, for unit_apply_melee_damage and for the report of a client to the host. */
#include "base_definitions.h"

/* object_index is the object that was hit. If it is NONE, the hit is on a breakable surface, which
   shatter_bit_slot, level_instance_slot and bsp_surface_index name. damage_scale goes from 0, the lowest
   damage, to 1, the full damage. damage_reporting_type is the kind of damage, the attack_category of
   s_damage_event. */
struct s_unit_melee_hit
{
	long object_index;
	long shatter_bit_slot;
	long level_instance_slot;
	long bsp_surface_index;
	short material_index;
	byte unknown12[2];
	real damage_scale;
#if GAME_BUILD
	/* A byte in the PC version, because it holds more values than a bool can. */
	byte damage_reporting_type;
#else
	bool damage_reporting_type;
#endif
};

typedef char assert_unit_hit_size[(sizeof(s_unit_melee_hit) == 0x1c) ? 1 : -1];

#endif
