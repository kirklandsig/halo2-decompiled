#ifndef UNIT_HIT_H
#define UNIT_HIT_H

#include "base_definitions.h"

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
	byte damage_reporting_type; /* a kind of damage, which goes to the damage data's byte at +0x84 (src/damage.cpp) */
#else
	bool damage_reporting_type;
#endif
};

typedef char assert_unit_hit_size[(sizeof(s_unit_melee_hit) == 0x1c) ? 1 : -1];

#endif
