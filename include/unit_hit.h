/* A melee strike can damage an object or shatter a surface. Clients send the hit to the host. */

#ifndef UNIT_HIT_H
#define UNIT_HIT_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The attacker records the collision for unit_apply_melee_damage. */
struct s_unit_melee_hit
{
	long object_index; /* NONE for a surface hit. */
	long shatter_bit_slot; /* Bit in the structure's or instance's intact mask, or NONE. */
	long level_instance_slot; /* Geometry instance, or NONE for the structure itself. */
	long bsp_surface_index; /* Collision face in the structure or geometry instance, or NONE without a breakable surface. */
	short material_index; /* Global material of the hit. */
	byte unknown12[2];
	real damage_scale; /* 0 gives minimum damage, 1 the full damage roll. */
	/* The whole byte becomes the damage event's attack category, even in the console bool field. */
#if GAME_BUILD
	byte damage_reporting_type;
#else
	bool damage_reporting_type;
#endif
};

CHECK_SIZE(s_unit_melee_hit, 0x1c);

#endif
