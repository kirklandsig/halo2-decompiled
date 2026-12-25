/* Views of an object and of its entry in the object table, and the definition of an object function, used by
   region and function lookups. */
#ifndef OBJECT_REGIONS_H
#define OBJECT_REGIONS_H
#include "base_definitions.h"
#include "particle_properties.h"
#include "layout_checks.h"
#include "string_handles.h"

// The permutation block has two byte arrays (current and saved) followed by one
// choice per region. The model selects the effect for each choice.
struct s_region_permutation_choice
{
	char permutation_index;
	byte damage_state;
	byte state_flags;
	byte unknown03;
	long effect_index;
};
CHECK_SIZE(s_region_permutation_choice, 8);
CHECK_OFFSET(s_region_permutation_choice, effect_index, 4);
enum
{
	k_region_permutation_array_count = 2,
	k_region_permutation_bytes = k_region_permutation_array_count + (long)sizeof(s_region_permutation_choice)
};

struct s_object
{
	long definition_index;
	dword : 26;
	dword is_variant_child : 1;
	dword : 5;
	byte unknown08[0xc];
	long parent_index;
	byte unknown18[0xc0 - 0x18];
	word physics_and_script_flags;
	byte unknownc2[0x124 - 0xc2];
	short change_colors_size;
	short change_colors_offset;
};

struct s_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_object *object;
};

struct s_object_function_ab
{
	dword flags;
	long input_name;
	long output_name;
	long enable_name;
	real threshold;
	s_tag_data curve;
	long scale_name;
};

CHECK_OFFSET(s_object, physics_and_script_flags, 0xc0);
CHECK_OFFSET(s_object_header, object, 8);
CHECK_SIZE(s_object_function_ab, 0x20);
CHECK_OFFSET(s_object_function_ab, curve, 0x14);

union point3f;

void __fastcall object_set_variant(long object_index, string_handle name);

/* Stops the blend from an object's last animation pose, so that the new pose shows at once. */
void __fastcall object_cancel_pose_blend(long object_index);

/* Picks and saves each region's permutation and updates effects and physics. With a model, regions marked
   in fixed_region_mask get NONE. Without a model, every region gets permutation zero. */
void __stdcall object_choose_permutations(long object_index, dword fixed_region_mask);

bool __fastcall object_is_descendant_of(long ancestor_index, long object_index);

/* Sets one of an object's tint colors, both the base and the current one. */
bool __fastcall object_change_color_store(long object_index, long index, point3f const *point);

void __stdcall object_set_region_state_flag(
	long object_index, long region_index, long bit_index, long bit_mask);

#endif
