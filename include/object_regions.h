/* What an object looks like. A region is a part of its model and a permutation one look of that part. The object's
   model variant offers permutations for each region, and damage and state flags can change the choice.
   Also here: the records of the named functions that drive colors and effects, views of an object for parent and
   tint lookups, and changes to tint colors and pose blends. */

#ifndef OBJECT_REGIONS_H
#define OBJECT_REGIONS_H

#include "base_definitions.h"
#include "particle_properties.h"
#include "layout_checks.h"
#include "string_handles.h"
#include "object_region_choices.h"

/* An object stores three arrays with one entry per region: a byte for the permutation shown now, a byte for the
   one chosen at creation and an s_region_permutation_choice. */
enum
{
	k_region_permutation_none = 0xff,  /* in either array, for a region that shows nothing */
	k_region_permutation_array_count = 2,  /* the two byte arrays, which come before the choices */
	/* what one region takes in all three arrays */
	k_region_permutation_bytes = k_region_permutation_array_count + (long)sizeof(s_region_permutation_choice)
};

/* View of s_object_common_datum for parent, function and tint lookups. It tests the variant
   child bit directly. object_base_type.cpp and weapon_holder.cpp each declare an s_object of their own
   with other fields. */
struct s_object
{
	long definition_index;
	dword : 26;
	dword is_variant_child : 1;  /* created by its parent's model variant */
	dword : 5;
	byte unknown08[4];
	long next_sibling_index;
	long first_child_index;
	long parent_index;  /* NONE for a root object */
	byte unknown18[0xc0 - 0x18];
	word rigid_body_flags;
	byte unknownc2[0x124 - 0xc2];
	short change_colors_size;  /* bytes in the base and current tint arrays together */
	short change_colors_offset;  /* byte offset from the object, NONE without tints */
};

/* Same slot as s_object_header_datum, pointing to the variant child view above. */
struct s_object_header
{
	short identifier;  /* high half of an object index, zero for an empty slot */
	byte flags;
	byte type;  /* e_object_kind */
	short cluster_index;
	short size;
	s_object *object;
};

/* One entry in the object definition maps an input to a named output through a curve. */
struct s_object_function_definition
{
	/* The k_function_ flags of object_function_evaluate.cpp. Bits 0 and 1 concern curves that are not periodic:
	   bit 0 inverts the input and bit 1 requires an enabled input. Bit 2 forces the result on, but the gate
	   enable_name can still turn it off. Bit 3 offsets a periodic curve's time separately for each object. */
	dword flags;
	long input_name;
	long output_name;
	long enable_name;  /* optional gate supplied by an object type */
	real threshold;  /* positive values require a strictly higher output unless forced on or supplied by a script */
	s_tag_data curve;
	long scale_name;  /* optional named multiplier */
};

CHECK_OFFSET(s_object, rigid_body_flags, 0xc0);
CHECK_SIZE(s_object_header, 0xc);
CHECK_OFFSET(s_object_header, cluster_index, 4);
CHECK_OFFSET(s_object_header, size, 6);
CHECK_OFFSET(s_object_header, object, 8);
CHECK_SIZE(s_object_function_definition, 0x20);
CHECK_OFFSET(s_object_function_definition, curve, 0x14);

union point3f;

/* Stores the model variant index. A zero name selects the object definition's default variant. */
void __fastcall object_set_variant(long object_index, string_handle name);

/* Clears the pose blend and wakes the object and its parents. Requires an animation state. */
void __fastcall object_cancel_pose_blend(long object_index);

/* Picks and saves each region's first permutation, at random by weight from what the variant offers, and updates
   effects and physics. With a model, regions marked in hidden_region_mask get NONE. Without a model, every region
   gets permutation zero. */
void __stdcall object_choose_permutations(long object_index, dword hidden_region_mask);

/* True for the ancestor itself or any object attached below it. Either index being NONE returns false. */
bool __fastcall object_is_descendant_of(long ancestor_index, long object_index);

/* Sets both base and current tint and returns true if the tint index is valid.
   A successful change refreshes the cached colors. An invalid index returns false. */
bool __fastcall object_change_color_store(long object_index, long tint_index, point3f const *color);

/* Requests a permutation change for one region or all regions for NONE. Each region's bit in the
   low 16 bits of bit_mask supplies the requested value of flag bit_index. Damage stays unchanged.
   If no choice matches, tries again with all flags clear. Does nothing without a model. */
void __stdcall object_set_region_state_flag(
	long object_index, long region_index, long bit_index, long bit_mask);

#endif
