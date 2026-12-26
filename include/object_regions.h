/* The object's model variant determines which permutations its regions can show. Damage, state flags
   and named functions can change its appearance during play. */

#ifndef OBJECT_REGIONS_H
#define OBJECT_REGIONS_H

#include "base_definitions.h"
#include "particle_properties.h"
#include "layout_checks.h"
#include "string_handles.h"

/* The object stores one choice per region after the current and saved permutation arrays.
   s_damage_region_choice in damage.cpp reads damage_state and state_flags as char. */
struct s_region_permutation_choice
{
	char permutation_index;  /* choice within the variant, NONE if absent */
	byte damage_state;
	byte state_flags;  /* bit 0 for firing weapons or fast vehicle regions, bit 2 for depleted shields */
	byte unknown03;
	long effect_index;  /* last damage effect started for this region, or NONE */
};
CHECK_SIZE(s_region_permutation_choice, 8);
CHECK_OFFSET(s_region_permutation_choice, effect_index, 4);

/* Bytes per region across all three arrays. */
enum
{
	k_region_permutation_array_count = 2,
	k_region_permutation_bytes = k_region_permutation_array_count + (long)sizeof(s_region_permutation_choice)
};

/* View of the common object data used for parent, function and tint lookups. */
struct s_object
{
	long definition_index;
	dword : 26;
	dword is_variant_child : 1;
	dword : 5;
	byte unknown08[0xc];
	long parent_index;  /* NONE for a root object */
	byte unknown18[0xc0 - 0x18];
	word physics_and_script_flags;
	byte unknownc2[0x124 - 0xc2];
	short change_colors_size;  /* bytes in the base and current tint arrays together */
	short change_colors_offset;  /* byte offset from the object, NONE without tints */
};

/* Object table slot as read by the iterator and the checked lookups. */
struct s_object_header
{
	short identifier;  /* high half of an object index, zero for an empty slot */
	byte flags;
	byte type;  /* e_object_kind */
	byte unknown04[4];
	s_object *object;
};

/* One entry in the object definition maps an input to a named output through a curve. */
struct s_object_function_ab
{
	/* Bits 0 through 3 invert the input, require an enabled input, force the output on
	   and offset a periodic curve's time separately for each object. */
	dword flags;
	long input_name;
	long output_name;
	long enable_name;  /* optional gate supplied by an object type */
	real threshold;  /* positive values require a strictly higher output unless forced on or supplied by a script */
	s_tag_data curve;
	long scale_name;  /* optional named multiplier */
};

CHECK_OFFSET(s_object, physics_and_script_flags, 0xc0);
CHECK_OFFSET(s_object_header, object, 8);
CHECK_SIZE(s_object_function_ab, 0x20);
CHECK_OFFSET(s_object_function_ab, curve, 0x14);

union point3f;

/* Stores the model variant index. A zero name selects the object definition's default variant. */
void __fastcall object_set_variant(long object_index, string_handle name);

/* Clears the pose blend and wakes the object and its parents. Requires an animation state. */
void __fastcall object_cancel_pose_blend(long object_index);

/* Picks and saves each region's permutation and updates effects and physics. With a model, regions marked
   in fixed_region_mask get NONE. Without a model, every region gets permutation zero. */
void __stdcall object_choose_permutations(long object_index, dword fixed_region_mask);

/* True for the ancestor itself or any object attached below it. Either index being NONE returns false. */
bool __fastcall object_is_descendant_of(long ancestor_index, long object_index);

/* Sets both base and current tint and refreshes cached colors. An invalid tint index returns false. */
bool __fastcall object_change_color_store(long object_index, long tint_index, point3f const *color);

/* Requests a permutation change for one region or all regions for NONE. Each region's bit in the
   low 16 bits of bit_mask supplies the requested value of flag bit_index. Damage stays unchanged.
   If no choice matches, tries again with all flags clear. Does nothing without a model. */
void __stdcall object_set_region_state_flag(
	long object_index, long region_index, long bit_index, long bit_mask);

#endif
