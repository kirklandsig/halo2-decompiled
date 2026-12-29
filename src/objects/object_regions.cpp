// @flags /O2 /Gr
/* Chooses the permutations and damage states shown by an object's model regions. A region is a part of the model and
   a permutation one look of that part. Start at object_choose_permutations for creation and
   object_region_change_damage_state for damage. Also sets the object's model variant, which offers the permutations,
   ends pose blends, and reads and sets the tint colors. Each region has two permutation bytes,
   current and saved, in separate arrays followed by the damage and effect choices. */
#include "base_definitions.h"
#include "object_datum.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_regions.h"
#include "model_name_lookup.h"
#include <string.h>

#include "simulation_entity_create.h"
#include "effect_instances.h"
#include "game_physlib_world.h"
#include "render_model_nodes_and_permutations.h"
#include "object_render_cache.h"
#include "object_base_type.h"
#include "object_tag_definitions.h"
#include "animation_state.h"
#include "object_kinds.h"
#include "scenery.h"
#include "scenery_animation.h"
#include <xmmintrin.h>

enum
{
	k_previous_permutation_capacity = k_model_region_limit,
	k_no_permutation_choice = 0xff, /* NONE in the char that stores the choice */
};

CHECK_OFFSET(s_animation_state, pose_blend, 0x64);
CHECK_OFFSET(s_object_definition, default_model_variant, 0x30);

void __stdcall object_region_change_damage_state(long object_index, long region_index, long state, bool force);

// Requests a damage state for each region. Lower states and requests with no matching choice are ignored.
// The volatile pointer is there to match the original's code.
// @retail 0xbf890
void object_set_region_states(long object_index, byte const *states)
{
	s_object_common_datum volatile *object = OBJECT_DATUM_AT(object_index);
	long count = object->region_permutations_size / k_region_permutation_bytes;
	for (long i = 0; i < count; ++i)
	{
		object_region_change_damage_state(object_index, i, states[i], false);
	}
}

// Stops the blend from the previous pose. This declaration keeps the blend reset out of line
// in the original compiler.
__declspec(noinline) void object_cancel_pose_blend(long object_index);

// Stops the blend from an object's last animation pose, so that the new pose shows at once.
// Requires an animation state.
// @retail 0xba3d0
void object_cancel_pose_blend(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_animation_blend_counter *blend = &((s_animation_state *)((byte *)object + object->animation_state_offset))->pose_blend;
	blend->duration_ticks = 0;
	blend->progress_ticks = 0;
	blend->blend_flags = 0;
	object_wake_with_parents(object_index);
}

// Sets the named permutation in the named region of an object, or in all regions when region_name is 0. A
// region that has no such permutation stays as it is; permutation_name 0 leaves a region with nothing to
// show.
// @retail 0xba410
void __stdcall object_set_permutation_by_name(long object_index, long region_name, long permutation_name)
{
	char previous[k_previous_permutation_capacity];
	s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (object_index & k_object_pool_index_mask);
	s_object_common_datum *object = header->object;
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	if (definition->model_tag_index != NONE)
	{
		long region_index = model_find_region(definition->model_tag_index, (string_handle)region_name);
		char *regions = (char *)object + object->region_permutations_offset;
		long count = object->region_permutations_size / k_region_permutation_bytes;
		memcpy(previous, regions, count);
		// Wake the bodies near scenery of the scenario before its look changes, as it can supply collision surfaces.
		// The low byte tells whether scenery_unregister has taken this object out of the surface lookup.
		if (header->type == _object_kind_scenery && object->scenario_placement_index != NONE &&
			!(*(byte const *)&((s_scenery_object_datum *)object)->flags & k_scenery_unregistered_flag))
			physlib_object_wake_neighbors(object_index);
		for (long i = 0; i < count; i++)
		{
			if (i == region_index || !region_name)
			{
				long permutation = model_region_find_permutation(i, definition->model_tag_index, (string_handle)permutation_name);
				if (permutation != NONE || !permutation_name)
				{
					// Set the visible model permutation directly and clear the variant choice used for damage.
					regions[i] = (char)permutation;
					s_region_permutation_choice *change =
						(s_region_permutation_choice *)(regions + count * k_region_permutation_array_count) + i;
					change->variant_permutation_index = k_no_permutation_choice;
					change->damage_state = k_default_region_damage_state;
					change->state_flags = k_region_state_flags_clear;
					change->effect_index = NONE;
				}
			}
		}
		object_update_effect_locations(object_index);
		physlib_object_on_permutation_change(previous, object_index);
	}
}

// Requests a damage state for one region or, for NONE, all regions. A lower state requires force.
// The object's model variant has to offer a permutation for the state, in the entry chosen last or, if none was, in
// any entry for the region. The region's state flags have to match too, but if nothing does, a second search
// drops them. Without a match the region stays as it is. If the object has a model, the function
// checks effect locations even when no region changes.
// @retail 0xba6f0
void __stdcall object_region_change_damage_state(long object_index, long region_index, long state, bool force)
{
	char previous[k_previous_permutation_capacity];
	s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (object_index & k_object_pool_index_mask);
	s_object_common_datum *object = header->object;
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	if (definition->model_tag_index != NONE)
	{
		long count = object->region_permutations_size / k_region_permutation_bytes;
		char *regions = (char *)object + object->region_permutations_offset;
		s_region_permutation_choice *choices =
			(s_region_permutation_choice *)(regions + count * k_region_permutation_array_count);
		memcpy(previous, regions, count);
		// Wake the bodies near scenery of the scenario before its look changes, as it can supply collision surfaces.
		// The low byte tells whether scenery_unregister has taken this object out of the surface lookup.
		if (header->type == _object_kind_scenery && object->scenario_placement_index != NONE &&
			!(*(byte const *)&((s_scenery_object_datum *)object)->flags & k_scenery_unregistered_flag))
			physlib_object_wake_neighbors(object_index);
		object_change_region_permutations(object_index, definition->model_tag_index, object->variant_index, region_index,
			state, force, NONE, 0, regions, choices);
		object_update_effect_locations(object_index);
		physlib_object_on_permutation_change(previous, object_index);
		object_wake_with_parents(object_index);
	}
}

// Sets an object's model variant from a name, or from the name in its definition.
// @retail 0xba540
void object_set_variant(long object_index, string_handle name)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	string_handle resolved = name;
	if (!resolved)
		resolved = (string_handle)definition->default_model_variant;
	object->variant_index = (char)model_find_variant(definition->model_tag_index, resolved);
}

// Writes the region count and any requested array addresses. The count output is required.
// The three arrays hold the current permutations, the permutations saved at creation and the
// variant choices, with one entry per region. The last two addresses travel as longs.
// The parameter order matches the original's code.
// @retail 0xba690
void object_get_region_arrays(long object_index, long *region_count, byte **current_permutations,
	long *saved_permutations, long *choices)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	*region_count = object->region_permutations_size;
	byte *regions = (byte *)object + object->region_permutations_offset;
	*region_count /= k_region_permutation_bytes;
	if (current_permutations)
		*current_permutations = regions;
	if (saved_permutations)
		*saved_permutations = (long)(regions + *region_count);
	if (choices)
		*choices = (long)(regions + k_region_permutation_array_count * *region_count);
}

// Picks and saves each region's initial permutation and updates effects and physics. The model draws by weight
// from what the variant offers. Otherwise it gives eligible permutations equal weight.
// The PC version considers only the first 32 eligible permutations.
// If none allow random selection, it uses permutation zero if present. Regions marked in hidden_region_mask get NONE.
// Without a model, every region gets permutation zero.
// @retail 0xba590
void __stdcall object_choose_permutations(long object_index, dword hidden_region_mask)
{
	byte *permutations;
	long count;
	long saved_permutations;
	long choices;
	char previous[k_previous_permutation_capacity];
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	object_get_region_arrays(object_index, &count, &permutations, &saved_permutations, &choices);
	memcpy(previous, permutations, count);
	if (definition->model_tag_index != NONE)
		render_model_choose_permutations(definition->model_tag_index, object->variant_index,
			(char *)permutations, (s_region_permutation_choice *)choices, hidden_region_mask);
	else
	{
		for (long i = 0; i < count; ++i)
		{
			permutations[i] = 0;
			s_region_permutation_choice *choice = &((s_region_permutation_choice *)choices)[i];
			choice->variant_permutation_index = k_no_permutation_choice;
			choice->damage_state = k_default_region_damage_state;
			choice->state_flags = k_region_state_flags_clear;
		}
	}
	memcpy((void *)saved_permutations, permutations, count);
	object_update_effect_locations(object_index);
	physlib_object_on_permutation_change(previous, object_index);
}

// Copies the current tint color and returns true if the tint index is valid.
// This declaration keeps the tint lookup out of line in the original compiler.
__declspec(noinline) bool object_get_tint_color(long object_index, long tint_index, point3f *color);

// Copies the current tint color and returns true if the tint index is valid.
// An invalid index gives false. At change_colors_offset the object holds its base colors
// followed by the same number of current colors.
// @retail 0xbad50
bool object_get_tint_color(long object_index, long tint_index, point3f *color)
{
	s_object *object = ((s_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
	point3f *base = (point3f *)(object->change_colors_offset + (byte *)object);
	bool result = false;
	long count = (long)((dword)(long)object->change_colors_size / (long)sizeof(color3f)) / k_object_tint_array_count;

	if (tint_index >= 0 && tint_index < count)
	{
		*color = base[count + tint_index];
		result = true;
	}
	return result;
}

// Sets the base and current tint colors and returns true if the tint index is valid.
// A successful change also refreshes the cached colors. An invalid index gives false.
// @retail 0xbacc0
bool object_change_color_store(long object_index, long tint_index, point3f const *color)
{
	bool result = false;
	s_object *object = ((s_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
	point3f *colors = (point3f *)((byte *)object + object->change_colors_offset);
	long count = (long)((dword)(long)object->change_colors_size / (long)sizeof(color3f)) / k_object_tint_array_count;
	if (tint_index >= 0 && tint_index < count)
	{
		colors[tint_index] = *color;
		colors[tint_index + count] = *color;
		object_render_state_update_colors(object_index, true);
		result = true;
	}
	return result;
}

// Requests a new permutation for one region or, for NONE, all regions. Each region's bit in bit_mask
// gives the requested value of state flag bit_index. A bit_mask of NONE asks for the flag in every region and
// zero asks for it in none. If no choice matches, it tries again with all flags clear.
// NONE for the damage state preserves the current damage. The
// volatile read matches the original's code.
// @retail 0xba7f0
void __stdcall object_set_region_state_flag(long object_index, long region_index, long bit_index, long bit_mask)
{
	char previous[k_previous_permutation_capacity];
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	long model_index = *(long volatile *)&definition->model_tag_index;
	if (model_index != NONE)
	{
		char *regions = (char *)object + object->region_permutations_offset;
		long count = object->region_permutations_size / k_region_permutation_bytes;
		memcpy(previous, regions, count);
		object_change_region_permutations(object_index, model_index, object->variant_index, region_index,
			NONE, false, bit_index, (short)bit_mask, regions,
			(s_region_permutation_choice *)(regions + count * k_region_permutation_array_count));
		object_update_effect_locations(object_index);
		physlib_object_on_permutation_change(previous, object_index);
	}
}
