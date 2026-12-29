/* The record of what a unit's melee strike hit: an object to damage or a surface to shatter.
   unit_strike_melee fills it and unit_apply_melee_damage applies it. Clients send the hit to the host. */

#ifndef UNIT_HIT_H
#define UNIT_HIT_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "whole_byte.h"

/* What one strike hit, the material and the damage scale and kind. */
struct s_unit_melee_hit
{
	long object_index; /* NONE for a surface hit. */
	long shatter_bit_slot; /* Bit in the structure's or instance's intact mask, or NONE. */
	long level_instance_slot; /* Geometry instance, or NONE for the structure itself. */
	long bsp_surface_index; /* Collision face in the structure or geometry instance, or NONE without a breakable surface. */
	short material_index; /* Global material of the hit. */
	byte unknown12[2];
	real damage_scale; /* 0 gives minimum damage, 1 the full damage roll. */
	/* The kind of damage, such as _damage_melee_ordinary (e_damage_reporting_kind in damage.h).
	   unit_apply_melee_damage copies the whole byte into s_damage_event::damage_kind. The original declares this
	   field as a bool (see whole_byte.h). */
	t_whole_byte damage_reporting_type;
};

CHECK_SIZE(s_unit_melee_hit, 0x1c);

#endif
