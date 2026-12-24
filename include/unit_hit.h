#pragma once
#include "base_definitions.h"

struct s_unit_melee_hit
{
	long object_index;
	long unknown04;
	long unknown08;
	long unknown0c;
	short material_index;
	byte unknown12[2];
	real unknown14;
#if GAME_BUILD
	byte unknown18; /* a kind of damage, which goes to the damage data's byte at +0x84 (src/damage.cpp) */
#else
	bool unknown18;
#endif
};

typedef char assert_unit_hit_size[(sizeof(s_unit_melee_hit) == 0x1c) ? 1 : -1];
