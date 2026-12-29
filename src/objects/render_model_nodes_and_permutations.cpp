// @flags /O2 /arch:SSE /Gr
// Finds model nodes by name, supplies their default pose and builds their matrices. Chooses which permutation
// each region of an object shows and updates the choice when damage or a state flag changes. A region is a part
// of the model, such as the head, and a permutation one of its looks. A variant of the model limits the choice
// to some of the permutations and can name others, its alternatives, for damage and state flags.
// A state flag marks, for example, a weapon that is firing or a shield that is depleted.
// For the pose, start at render_model_build_node_matrices. For the looks, start at render_model_choose_permutations
// and object_change_region_permutations, at the end.

#include "model_tag.h"
#include "render_model_tag.h"
#include "scratch_pose.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "effects.h"
#include "matrix_products.h"
#include "matrix4x3.h"
#include "effect_instances.h"
#include "string_handles.h"
#include "object_function_lookup.h"
#include "object_regions.h"
#include "port_differences.h"

enum
{
	k_permutation_choice_limit = 32,
	k_permutation_is_not_random_flag = 1,
};

static inline s_model_tag_view *model_get_tag(long model_index)
{
	return (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
}

// Finds the model region that corresponds to a physics region, or returns NONE.
// The noinline declarations keep these lookups as calls in the original compiler.
__declspec(noinline) long model_get_region_at(long model_index, long physics_region_index);

// Maps a physics region back to a model region for damage, or returns NONE.
// @retail 0x16d890
long model_get_region_at(long model_index, long physics_region_index)
{
	s_model_tag_view *definition = model_get_tag(model_index);
	long result = NONE;
	long i;

	for (i = 0; i < definition->region_count; i++)
	{
		if (definition->region_mappings[i].physics_index == physics_region_index)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* Applies the same change of pose, delta, to the matrix of every descendant, leaving node_index itself alone.
   Each sibling list stops at the first index outside the model's node array or node_count. */
// @retail 0x16d8d0
void __stdcall render_model_build_child_node_matrices(s_render_model_tag_view const *definition, transform4x3f const *delta,
	long node_index, long node_count, transform4x3f *node_matrices)
{
	long child_index = definition->nodes[node_index].first_child_node_index;

	while (child_index >= 0 && child_index < definition->node_count && child_index < node_count)
	{
		s_render_model_node const *child = &definition->nodes[child_index];

		matrix4x3_concatenate(delta, &node_matrices[child_index], &node_matrices[child_index]);
		if (child->first_child_node_index != NONE)
		{
			render_model_build_child_node_matrices(definition, delta, child_index, node_count, node_matrices);
		}
		child_index = child->next_sibling_node_index;
	}
}

// Gives the default pose of a render model, one orientation for each node.
// @retail 0x16d940
void render_model_get_default_orientations(s_render_model_tag_view const *definition, rigid_transform_scaled *orientations)
{
	long i;

	for (i = 0; i < definition->node_count; i++)
	{
		s_render_model_node const *node = &definition->nodes[i];

		orientations[i].rotation = node->default_rotation;
		orientations[i].position = node->default_translation;
		orientations[i].scale = 1.0f;
	}
}

__declspec(noinline) long model_find_node_by_name(long model_index, long name);

// Finds a node of a model by name, or NONE. The result is also the index of the node's matrix in an object.
// @retail 0x16da90
long model_find_node_by_name(long model_index, long name)
{
	long result = NONE;

	if (model_index != NONE)
	{
		s_model_tag_view *definition = model_get_tag(model_index);
		long i;

		for (i = 0; i < definition->node_count; i++)
		{
			if (definition->nodes[i].name == name)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

__declspec(noinline) void *model_get_render_model(long model_index);

// Returns the render model referenced by the model tag.
// @retail 0x16ddf0
void *model_get_render_model(long model_index)
{
	return g_tag_instances[model_get_tag(model_index)->render_model_index & k_tag_index_mask].bytes;
}

/* Builds each node's matrix from its local pose in orientations and its parent's matrix. The given position
   and axes stand in for the parent of the root.
   The queue ensures that each parent has its matrix before its children need it. */
// @retail 0x16d9c0
void render_model_build_node_matrices(vector3f const *forward, vector3f const *up, point3f const *position,
	s_render_model_tag_view const *definition, transform4x3f *node_matrices, rigid_transform_scaled const *orientations)
{
	transform4x3f local_matrix;
	transform4x3f root_matrix;
	long node_queue[k_maximum_model_nodes];

	matrix4x3_from_position_and_axes(&root_matrix, position, forward, up);
	if (definition->node_count > 0)
	{
		long read_index = 0;
		long write_index;

		node_queue[0] = 0;
		write_index = 1;
		do
		{
			long node_index = node_queue[read_index++];
			s_render_model_node const *node = &definition->nodes[node_index];
			transform4x3f const *parent_matrix = node_index == 0 ? &root_matrix : &node_matrices[node->parent_node_index];

			matrix4x3_from_rigid_transform(&local_matrix, &orientations[node_index]);
			matrix4x3_concatenate(parent_matrix, &local_matrix, &node_matrices[node_index]);
			if (node->next_sibling_node_index != NONE)
			{
				node_queue[write_index++] = node->next_sibling_node_index;
			}
			if (node->first_child_node_index != NONE)
			{
				node_queue[write_index++] = node->first_child_node_index;
			}
		}
		while (read_index != write_index);
	}
}

// One look that a region can take, a candidate for permutation_choice_pick_weighted.
// permutation_index selects the visible model permutation. variant_permutation_index selects
// the variant entry whose alternatives can replace it on a later damage or flag change.
struct s_permutation_choice
{
	long permutation_index;
	long variant_permutation_index;  // NONE for choices outside the variant
	long damage_state;
	long state_flags;
	long effect_tag_index;
	long effect_marker_name;
	real weight;
};

// Picks one of the choices at random by weight and returns its index, or NONE if there are none.
// @retail 0x16dce0
long permutation_choice_pick_weighted(long count, s_permutation_choice const *choices)
{
	long result = NONE;

	if (count == 0)
	{
		result = NONE;
	}
	else if (count == 1)
	{
		result = 0;
	}
	else if (count > 1)
	{
		real total_weight = 0.0f;
		real random;
		real sum;
		long i;

		for (i = 0; i < count; i++)
		{
			total_weight = choices[i].weight + total_weight;
		}
		random = random_next_real(&g_random_seeds->deterministic_seed, NULL, 0);
		random *= total_weight;
		sum = 0.0f;
		for (i = 0; i < count; i++)
		{
			sum = choices[i].weight + sum;
			if (sum >= random || i == count - 1)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Each variant permutation can offer alternatives for specific damage states and flags.
struct s_model_variant_alternative
{
	byte unknown00[4];
	char permutation_index;
	byte state_flags;
	word damage_state;
	byte unknown08[4];
	long effect_tag_index;
	long effect_marker_name;
	real weight;
};
CHECK_SIZE(s_model_variant_alternative, 0x18);

struct s_model_variant_permutation
{
	byte unknown00[4];
	char permutation_index;
	byte unknown05[3];
	real weight;
	long alternative_count;
	s_model_variant_alternative *alternatives;
	byte unknown14[0x20 - 0x14];
};
CHECK_SIZE(s_model_variant_permutation, 0x20);

// Collects the looks that a variant offers for a region, at most one for each of its entries.
// variant_permutation_index limits this to one entry, or is NONE for all. With random set, for a new object,
// draws the entry's own look or one of its alternatives. Otherwise takes the look for the requested damage
// state and flags. If no entry has one, tries again without the flags.
// @retail 0x16dad0
void model_variant_region_get_choices(s_variant_region_choices const *region, long variant_permutation_index,
	long damage_state, long state_flags, bool random, long maximum_count, long *count, s_permutation_choice *choices)
{
	long passes = 1;

	do
	{
		long i;

		passes--;
		for (i = 0; i < region->permutation_count; i++)
		{
			if (variant_permutation_index == NONE || variant_permutation_index == i)
			{
				s_model_variant_permutation const *permutation = &region->permutations[i];
				long choice_damage_state = damage_state;
				byte choice_state_flags = (byte)state_flags;
				long choice_permutation_index;
				long effect_marker_name = _string_id_none;
				long effect_tag_index = NONE;

				// Give each alternative a slice of the unit interval. The base gets the rest.
				if (random && permutation->alternative_count > 0)
				{
					real random_value = random_next_real(&g_random_seeds->deterministic_seed, NULL, 0);
					real sum = 0.0f;
					long j;

					for (j = 0; j < permutation->alternative_count; j++)
					{
						s_model_variant_alternative const *alternative = &permutation->alternatives[j];
						real next_sum = alternative->weight + sum;

						if (next_sum > random_value)
						{
							choice_permutation_index = alternative->permutation_index;
							effect_tag_index = alternative->effect_tag_index;
							effect_marker_name = alternative->effect_marker_name;
							choice_damage_state = alternative->damage_state;
							choice_state_flags = alternative->state_flags;
							goto found;
						}
						sum = next_sum;
					}
					choice_permutation_index = permutation->permutation_index;
				}
				else if (damage_state == k_default_region_damage_state && state_flags == k_region_state_flags_clear)
				{
					choice_permutation_index = permutation->permutation_index;
				}
				else
				{
					// Match both fields on this pass. If no entry matches, the next pass can drop the flags.
					long j;

					for (j = 0; j < permutation->alternative_count; j++)
					{
						s_model_variant_alternative const *alternative = &permutation->alternatives[j];

						if (alternative->damage_state == damage_state && alternative->state_flags == state_flags)
						{
							choice_permutation_index = alternative->permutation_index;
							effect_tag_index = alternative->effect_tag_index;
							effect_marker_name = alternative->effect_marker_name;
							goto found;
						}
					}
					continue;
				}
found:
				// The final draw uses the variant entry's weight even when an alternative was chosen.
				if (*count < maximum_count)
				{
					choices[*count].permutation_index = choice_permutation_index;
					choices[*count].variant_permutation_index = i;
					choices[*count].damage_state = choice_damage_state;
					choices[*count].state_flags = choice_state_flags;
					choices[*count].effect_tag_index = effect_tag_index;
					choices[*count].effect_marker_name = effect_marker_name;
					choices[*count].weight = permutation->weight;
					(*count)++;
				}
			}
		}
		// If no permutation matched, try the same damage state without flags.
		if (*count == 0 && state_flags)
		{
			passes++;
			state_flags = k_region_state_flags_clear;
		}
	}
	while (passes);
}

/* Fills in a choice of a permutation outside the variant, without damage, flags or an effect. */
static inline void permutation_choice_add_default(s_permutation_choice *choice, long permutation_index)
{
	choice->permutation_index = permutation_index;
	choice->variant_permutation_index = NONE;
	choice->damage_state = k_default_region_damage_state;
	choice->state_flags = k_region_state_flags_clear;
	choice->effect_tag_index = NONE;
	choice->effect_marker_name = _string_id_none;
	choice->weight = 1.0f;
}

// Chooses a look for each region of a new object, at random by weight, from what the variant offers or else from
// the permutations that allow random selection. If there are none, uses the first one.
// Regions in hidden_region_mask get no look.
// @retail 0x16d280
void render_model_choose_permutations(long model_index, long variant_index, char *permutation_indices,
	s_region_permutation_choice *region_choices, dword hidden_region_mask)
{
	s_model_tag_view *definition = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
	long region_index;

	// Clear both the visible selection and the state used for later changes.
	for (region_index = 0; region_index < definition->region_count; region_index++)
	{
		permutation_indices[region_index] = NONE;
		region_choices[region_index].variant_permutation_index = NONE;
		region_choices[region_index].damage_state = k_default_region_damage_state;
		region_choices[region_index].state_flags = k_region_state_flags_clear;
		region_choices[region_index].effect_index = NONE;
	}

	for (region_index = 0; region_index < definition->region_count; region_index++)
	{
		s_model_region_mapping *region = &definition->region_mappings[region_index];
		s_permutation_choice choices[k_permutation_choice_limit];
		long count = 0;

		// Start with the choices offered by the object variant.
		if (variant_index != NONE)
		{
			s_model_variant *variant = &definition->variants[variant_index];
			long variant_region_index = NONE;

			if (model_index != NONE && variant_index != NONE && region_index != NONE)
			{
				// Keep the separate tag read for the original load order.
				variant_region_index = ((s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes)->
					variants[variant_index].region_indices[region_index];
			}
			if (variant_region_index != NONE)
			{
				model_variant_region_get_choices(&variant->regions[variant_region_index], NONE,
					k_default_region_damage_state, k_region_state_flags_clear, true, NUMBEROF(choices), &count, choices);
			}
		}

		// Without variant choices, give every eligible model permutation equal weight.
		if (count == 0)
		{
			long permutation_index;

			for (permutation_index = 0; permutation_index < region->permutation_count; permutation_index++)
			{
				if (!(region->permutations[permutation_index].flags & k_permutation_is_not_random_flag))
				{
					PORT_BREAK_WITH_NOTE_IF(count >= (long)NUMBEROF(choices),
						"a part of a model has more than 32 looks to choose from: the rest is never chosen");
					choices[count].permutation_index = permutation_index;
					choices[count].variant_permutation_index = NONE;
					choices[count].damage_state = k_default_region_damage_state;
					choices[count].state_flags = k_region_state_flags_clear;
					choices[count].effect_tag_index = NONE;
					choices[count].effect_marker_name = _string_id_none;
					choices[count].weight = 1.0f;
					count++;
				}
			}
			if (count == 0 && region->permutation_count > 0)
			{
				permutation_choice_add_default(&choices[0], 0);
				count = 1;
			}
		}

		// Regions in the mask stay at NONE and are hidden.
		if (!(hidden_region_mask & (1 << region_index)))
		{
			long choice_index = permutation_choice_pick_weighted(count, choices);

			if (choice_index != NONE)
			{
				s_permutation_choice *choice = &choices[choice_index];

				permutation_indices[region_index] = (char)choice->permutation_index;
				region_choices[region_index].variant_permutation_index = (char)choice->variant_permutation_index;
				region_choices[region_index].state_flags = (byte)choice->state_flags;
				region_choices[region_index].damage_state = (byte)choice->damage_state;
			}
		}
	}
}

__declspec(noinline) void effect_parameters_initialize(s_effect_parameters *parameters);

// Changes the selected regions' permutations and returns true if any region finds a match.
// The search tries the requested damage state and flags first, then the same damage state without flags.
// A region filter of NONE selects all regions. A damage state of NONE keeps each region at its current
// damage level. Only force allows a lower level.
// bit_index selects a state flag, or NONE to request the current flags. Each region's bit in bit_mask gives
// the requested value of that flag. A match on the second search clears all the flags.
// @retail 0x16d660
bool object_change_region_permutations(long object_index, long model_index, long variant_index, long region_filter,
	long damage_state, bool force, long bit_index, short bit_mask, char *permutation_indices,
	s_region_permutation_choice *region_choices)
{
	s_model_tag_view *definition = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
	bool result = false;
	long region_index;

	for (region_index = 0; region_index < definition->region_count; region_index++)
	{
		s_region_permutation_choice *region_choice = &region_choices[region_index];
		long wanted_damage_state;
		dword wanted_state_flags;

		if (damage_state == NONE)
		{
			wanted_damage_state = (char)region_choice->damage_state;
		}
		else
		{
			wanted_damage_state = damage_state;
		}

		// This region's bit in the mask supplies the new value of one flag.
		wanted_state_flags = region_choice->state_flags;
		if (bit_index != NONE)
		{
			if (bit_mask & (1 << region_index))
			{
				wanted_state_flags |= 1 << bit_index;
			}
			else
			{
				wanted_state_flags &= ~(1 << bit_index);
			}
		}

		// Only forced changes can reverse damage.
		if ((wanted_damage_state >= (char)region_choice->damage_state || force) &&
			(region_filter == NONE || region_filter == region_index))
		{
			// A saved variant_permutation_index of NONE lets all entries of this variant region compete.
			s_permutation_choice choices[k_permutation_choice_limit];
			long variant_region_index = NONE;
			long count;
			long choice_index;

			if (model_index != NONE && variant_index != NONE && region_index != NONE)
			{
				// Keep the separate tag read for the original load order.
				variant_region_index = ((s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes)->
					variants[variant_index].region_indices[region_index];
			}
			count = 0;
			if (variant_region_index != NONE)
			{
				model_variant_region_get_choices(&definition->variants[variant_index].regions[variant_region_index],
					region_choice->variant_permutation_index, wanted_damage_state, wanted_state_flags, false,
					NUMBEROF(choices), &count, choices);
			}

			// Keep the old selection if the variant offers no match.
			choice_index = permutation_choice_pick_weighted(count, choices);
			if (choice_index != NONE)
			{
				s_permutation_choice *choice = &choices[choice_index];

				permutation_indices[region_index] = (char)choice->permutation_index;
				region_choice->variant_permutation_index = (char)choice->variant_permutation_index;
				// Flag changes alone leave the damage effect running.
				if ((char)region_choice->damage_state != choice->damage_state)
				{
					if (region_choice->effect_index != NONE)
					{
						effect_pause_or_finish(region_choice->effect_index, true);
					}
					if (choice->effect_tag_index != NONE)
					{
						s_effect_parameters parameters;

						effect_parameters_initialize(&parameters);
						parameters.tag_index = choice->effect_tag_index;
						parameters.object_index = object_index;
						parameters.marker_name = choice->effect_marker_name;
						parameters.scale_a_function = _object_function_one;
						parameters.scale_b_function = _object_function_one;
						parameters.flags = k_attach_effect | k_effect_uses_object_functions_flag;
						region_choice->effect_index = effect_new_from_parameters(&parameters);
					}
				}
				region_choice->damage_state = (byte)choice->damage_state;
				region_choice->state_flags = (byte)choice->state_flags;
				result = true;
			}
		}
	}
	return result;
}
