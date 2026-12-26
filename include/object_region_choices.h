#ifndef OBJECT_REGION_CHOICES_H
#define OBJECT_REGION_CHOICES_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The object stores one choice per region after the current and saved permutation arrays. */
struct s_region_permutation_choice
{
	char variant_permutation_index;  /* choice within the variant, NONE if absent */
	byte damage_state;
	byte state_flags;  /* bit 0 for firing weapons or fast vehicle regions, bit 2 for depleted shields */
	byte unknown03;
	long effect_index;  /* last damage effect started for this region, or NONE */
};
CHECK_SIZE(s_region_permutation_choice, 8);
CHECK_OFFSET(s_region_permutation_choice, effect_index, 4);

/* Damage, seats and vehicles read damage_state as signed. A vehicle's state selects hover wobble and
   determines when a wheel fails. The model uses the unsigned
   s_region_permutation_choice above for the same array. */
struct s_damage_region_choice
{
	char variant_permutation_index;
	char damage_state;
	char state_flags;
	byte unknown03;
	long effect_index;
};
CHECK_SIZE(s_damage_region_choice, 8);
CHECK_OFFSET(s_damage_region_choice, effect_index, 4);

#endif
