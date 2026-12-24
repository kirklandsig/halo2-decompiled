// @flags /O2 /arch:SSE /Gr
/* What the game asks of a model: its nodes by name, their default pose and their matrices, and which
   permutation, one of several looks, each region of an object shows. A permutation is picked by chance, and
   again when the damage state or a state flag of the region changes. */

#include "orientations_storage.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "effects.h"

/* A node of a render model: its place in the tree of nodes and its default pose. */
struct s_render_model_node
{
	long name;
	short parent_node_index;
	short first_child_node_index;
	short next_sibling_node_index;
	short unknown0a;
	point3f default_translation;
	quaternionf default_rotation;
	byte unknown28[0x60 - 0x28];
};

/* A region of a model with the index that render_model_find_marker_group looks for. It is the same block
   of the tag that s_model_variant_regions_view shows as regions. */
struct s_render_model_marker_group
{
	byte unknown00[5];
	char index;
	byte unknown06[0x10 - 6];
};

/* A node of a model, in the same order as the nodes of its render model. */
struct s_render_model_named_entry
{
	long name;
	byte unknown04[0x5c - 4];
};

/* Parts of two kinds of tags. The functions here that take a tag index read an object's model:
   model_index, which names its render model, and the two blocks after unknown50. Those that take a
   definition read a render model, which has the nodes. */
struct s_render_model_definition
{
	byte unknown00[4];
	long model_index;
	byte unknown08[0x48 - 0x8];
	long node_count;
	s_render_model_node *nodes;
	byte unknown50[0x70 - 0x50];
	long marker_group_count;
	s_render_model_marker_group *marker_groups;
	long named_entry_count;
	s_render_model_named_entry *named_entries;
};

int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

static inline s_render_model_definition *render_model_get(long render_model_index)
{
	return (s_render_model_definition *)g_tag_instances[render_model_index & 0xffff].bytes;
}

/* Kept out of line to match the original's code. */
__declspec(noinline) long render_model_find_marker_group(long render_model_index, long index);

/* Returns the region of a model that carries the given index, or NONE. damage_find_physics_root_node looks
   for the index that a physics node names. */
// @retail 0x16d890
long render_model_find_marker_group(long render_model_index, long index)
{
	s_render_model_definition *definition = render_model_get(render_model_index);
	long result = NONE;
	long i;

	for (i = 0; i < definition->marker_group_count; i++)
	{
		if (definition->marker_groups[i].index == index)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* Moves all nodes below node_index by applying parent_matrix to their matrices. The node itself is left as it
   is. */
// @retail 0x16d8d0
void __stdcall render_model_build_child_node_matrices(s_render_model_definition const *definition, transform4x3f const *parent_matrix,
	long node_index, long node_count, transform4x3f *field_50)
{
	long child_index = definition->nodes[node_index].first_child_node_index;

	while (child_index >= 0 && child_index < definition->node_count && child_index < node_count)
	{
		s_render_model_node const *child = &definition->nodes[child_index];

		matrix4x3_concatenate(parent_matrix, &field_50[child_index], &field_50[child_index]);
		if (child->first_child_node_index != NONE)
		{
			render_model_build_child_node_matrices(definition, parent_matrix, child_index, node_count, field_50);
		}
		child_index = child->next_sibling_node_index;
	}
}

// Gives the default pose of a render model, one orientation for each node.
// @retail 0x16d940
void render_model_get_default_orientations(s_render_model_definition const *definition, rigid_transform_scaled *orientations)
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

/* Kept out of line to match the original's code. */
__declspec(noinline) long render_model_find_named_entry(long render_model_index, long name);

// Finds a node of a model by name, or NONE. The result is also the index of the node's matrix in an object.
// @retail 0x16da90
long render_model_find_named_entry(long render_model_index, long name)
{
	long result = NONE;

	if (render_model_index != NONE)
	{
		s_render_model_definition *definition = render_model_get(render_model_index);
		long i;

		for (i = 0; i < definition->named_entry_count; i++)
		{
			if (definition->named_entries[i].name == name)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

/* Kept out of line to match the original's code. */
__declspec(noinline) void *render_model_get_model_definition(long render_model_index);

// Returns the definition of the render model that a model names. Despite its name, the parameter is the
// model.
// @retail 0x16ddf0
void *render_model_get_model_definition(long render_model_index)
{
	return g_tag_instances[render_model_get(render_model_index)->model_index & 0xffff].bytes;
}

void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
void __stdcall matrix4x3_to(transform4x3f *out, rigid_transform_scaled const *orientation);

#define MACRO_D9C4AE 255
#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

/* Computes the matrices of all nodes from a pose, with the root placed at the given position and axes. The
   nodes go through a queue, so that each parent has its matrix before its children need it. */
// @retail 0x16d9c0
void render_model_build_node_matrices(vector3f const *forward, vector3f const *up, point3f const *position,
	s_render_model_definition const *definition, transform4x3f *field_50, rigid_transform_scaled const *orientations)
{
	transform4x3f local_matrix;
	transform4x3f root_matrix;
	long node_queue[MACRO_D9C4AE];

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
			transform4x3f const *parent_matrix = node_index == 0 ? &root_matrix : &field_50[node->parent_node_index];

			matrix4x3_to(&local_matrix, &orientations[node_index]);
			matrix4x3_concatenate(parent_matrix, &local_matrix, &field_50[node_index]);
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

/* A permutation that can be chosen. index is its place in the variant's region, or NONE when it does not
   come from a variant. name is the damage state it is for, and the effect belongs to that state. */
struct s_permutation_choice
{
	long permutation_index;
	long index;
	long name;
	long state_flags;
	long effect_tag_index;
	long effect_marker_name;
	real weight;
};

// Picks one of the choices at random by weight and returns its index, or -1 if there are none.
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
		real total = 0.0f;
		real random;
		real sum;
		long i;

		for (i = 0; i < count; i++)
		{
			total = choices[i].weight + total;
		}
		random = random_next_real(&g_random_seeds->deterministic_seed, NULL, 0);
		random *= total;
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

/* What a variant can show in one region: its permutations, each with alternatives that take its place in a
   damage state (name) and with certain state flags. The weights decide the choice by chance. */
struct s_model_variant_alternative
{
	byte unknown00[4];
	char permutation_index;
	byte state_flags;
	word name;
	byte unknown08[4];
	long effect_tag_index;
	long effect_marker_name;
	real weight;
};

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

struct s_variant_region_choices
{
	byte unknown00[8];
	long permutation_count;
	s_model_variant_permutation *permutations;
	byte unknown10[0x14 - 0x10];
};

/* Collects the permutations that a variant offers for a region, or only the one at permutation_index. With
   random, each gives one of its alternatives by chance, or itself where the weights leave room. Without
   it, name is the damage state and value the state flags that an alternative must have; 0 and 0 give the
   permutation itself. If nothing has the flags, a second pass looks again without them. */
// @retail 0x16dad0
void model_variant_region_get_choices(s_variant_region_choices const *region, long permutation_index, long name, long value,
	bool random, long maximum_count, long *count, s_permutation_choice *choices)
{
	long passes = 1;

	do
	{
		long i;

		passes--;
		for (i = 0; i < region->permutation_count; i++)
		{
			if (permutation_index == NONE || permutation_index == i)
			{
				s_model_variant_permutation const *permutation = &region->permutations[i];
				long choice_name = name;
				byte choice_value = (byte)value;
				long choice_permutation_index;
				long unknown10 = 0;
				long unknown0c = NONE;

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
							unknown0c = alternative->effect_tag_index;
							unknown10 = alternative->effect_marker_name;
							choice_name = alternative->name;
							choice_value = alternative->state_flags;
							goto found;
						}
						sum = next_sum;
					}
					choice_permutation_index = permutation->permutation_index;
				}
				else if (!name && !value)
				{
					choice_permutation_index = permutation->permutation_index;
				}
				else
				{
					long j;

					for (j = 0; j < permutation->alternative_count; j++)
					{
						s_model_variant_alternative const *alternative = &permutation->alternatives[j];

						if (alternative->name == name && alternative->state_flags == value)
						{
							choice_permutation_index = alternative->permutation_index;
							unknown0c = alternative->effect_tag_index;
							unknown10 = alternative->effect_marker_name;
							goto found;
						}
					}
					continue;
				}
found:
				if (*count < maximum_count)
				{
					choices[*count].permutation_index = choice_permutation_index;
					choices[*count].index = i;
					choices[*count].name = choice_name;
					choices[*count].state_flags = choice_value;
					choices[*count].effect_tag_index = unknown0c;
					choices[*count].effect_marker_name = unknown10;
					choices[*count].weight = permutation->weight;
					(*count)++;
				}
			}
		}
		if (*count == 0 && value)
		{
			passes++;
			value = 0;
		}
	}
	while (passes);
}

/* The regions of a model and their permutations. Bit 0 of a permutation's flags keeps it out of the random
   choice. */
struct s_render_model_permutation
{
	long name;
	byte flags;
	byte unknown05[3];
};

struct s_render_model_region
{
	byte unknown00[8];
	long permutation_count;
	s_render_model_permutation *permutations;
};

/* A variant of a model. region_indices gives the entry of regions for each region of the model, or NONE. */
struct s_model_variant
{
	byte unknown00[4];
	char region_indices[16];
	byte unknown14[4];
	s_variant_region_choices *regions;
	byte unknown1c[0x38 - 0x1c];
};

/* The parts of a model that the choice of permutations reads. */
struct s_model_variant_regions_view
{
	byte unknown00[0x54];
	s_model_variant *variants;
	byte unknown58[0x70 - 0x58];
	long region_count;
	s_render_model_region *regions;
};

/* What an object keeps of the choice for one of its regions: the place of the permutation in the variant's
   region, the damage state (name), the state flags and the effect that runs for them. */
struct s_region_permutation_choice
{
	char permutation_index;
	byte name;
	byte state_flags;
	byte unknown03;
	long effect_index;
};

static inline void permutation_choice_add_default(s_permutation_choice *choice, long permutation_index)
{
	choice->permutation_index = permutation_index;
	choice->index = NONE;
	choice->name = 0;
	choice->state_flags = 0;
	choice->effect_tag_index = NONE;
	choice->effect_marker_name = 0;
	choice->weight = 1.0f;
}

/* Picks the permutations of a new object by chance, from its variant or, where that has nothing for a
   region, from all permutations of the region. A region without any that may be chosen takes its first
   one. Regions with their bit in fixed_region_mask stay at NONE. */
// @retail 0x16d280
void render_model_choose_permutations(long render_model_index, long variant_index, char *permutation_indices,
	s_region_permutation_choice *region_choices, dword fixed_region_mask)
{
	s_model_variant_regions_view *definition = (s_model_variant_regions_view *)g_tag_instances[render_model_index & 0xffff].bytes;
	long region_index;

	for (region_index = 0; region_index < definition->region_count; region_index++)
	{
		permutation_indices[region_index] = NONE;
		region_choices[region_index].permutation_index = NONE;
		region_choices[region_index].name = 0;
		region_choices[region_index].state_flags = 0;
		region_choices[region_index].effect_index = NONE;
	}
	for (region_index = 0; region_index < definition->region_count; region_index++)
	{
		s_render_model_region *region = &definition->regions[region_index];
		s_permutation_choice choices[32];
		long count = 0;

		if (variant_index != NONE)
		{
			s_model_variant *variant = &definition->variants[variant_index];
			long variant_region_index = NONE;

			if (render_model_index != NONE && variant_index != NONE && region_index != NONE)
			{
				variant_region_index = ((s_model_variant_regions_view *)g_tag_instances[render_model_index & 0xffff].bytes)->
					variants[variant_index].region_indices[region_index];
			}
			if (variant_region_index != NONE)
			{
				model_variant_region_get_choices(&variant->regions[variant_region_index], NONE, 0, 0, true,
					NUMBEROF(choices), &count, choices);
			}
		}
		if (count == 0)
		{
			long permutation_index;

			for (permutation_index = 0; permutation_index < region->permutation_count; permutation_index++)
			{
				if (!(region->permutations[permutation_index].flags & 1))
				{
					choices[count].permutation_index = permutation_index;
					choices[count].index = NONE;
					choices[count].name = 0;
					choices[count].state_flags = 0;
					choices[count].effect_tag_index = NONE;
					choices[count].effect_marker_name = 0;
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
		if (!(fixed_region_mask & (1 << region_index)))
		{
			long choice_index = permutation_choice_pick_weighted(count, choices);

			if (choice_index != NONE)
			{
				s_permutation_choice *choice = &choices[choice_index];

				permutation_indices[region_index] = (char)choice->permutation_index;
				region_choices[region_index].permutation_index = (char)choice->index;
				region_choices[region_index].state_flags = (byte)choice->state_flags;
				region_choices[region_index].name = (byte)choice->name;
			}
		}
	}
}

__declspec(noinline) void effect_parameters_initialize(s_effect_parameters *parameters);
long __stdcall effect_new_from_parameters(s_effect_parameters *parameters);
void effect_pause_or_finish(long effect_index, bool flag);

/* Picks the permutations of an object again, in one region or, for a region_filter of NONE, in all, and
   tells whether any was found. name is the new damage state, NONE to keep the present one; only force lets
   a region go back to a lower state. With a bit_index, that state flag of each region is set to the
   region's bit in bit_mask. A change of the damage state ends the effect of the old one and starts that of
   the new one. */
// @retail 0x16d660
bool object_change_region_permutations(long object_index, long render_model_index, long variant_index, long region_filter,
	long name, bool force, long bit_index, short bit_mask, char *permutation_indices, s_region_permutation_choice *region_choices)
{
	s_model_variant_regions_view *definition = (s_model_variant_regions_view *)g_tag_instances[render_model_index & 0xffff].bytes;
	bool result = false;
	long region_index;

	for (region_index = 0; region_index < definition->region_count; region_index++)
	{
		s_region_permutation_choice *region_choice = &region_choices[region_index];
		long wanted_name;
		dword value;

		if (name == NONE)
		{
			wanted_name = (char)region_choice->name;
		}
		else
		{
			wanted_name = name;
		}
		value = region_choice->state_flags;
		if (bit_index != NONE)
		{
			if (bit_mask & (1 << region_index))
			{
				value |= 1 << bit_index;
			}
			else
			{
				value &= ~(1 << bit_index);
			}
		}
		if ((wanted_name >= (char)region_choice->name || force) && (region_filter == NONE || region_filter == region_index))
		{
			s_permutation_choice choices[32];
			long variant_region_index = NONE;
			long count;
			long choice_index;

			if (render_model_index != NONE && variant_index != NONE && region_index != NONE)
			{
				variant_region_index = ((s_model_variant_regions_view *)g_tag_instances[render_model_index & 0xffff].bytes)->
					variants[variant_index].region_indices[region_index];
			}
			count = 0;
			if (variant_region_index != NONE)
			{
				model_variant_region_get_choices(&definition->variants[variant_index].regions[variant_region_index],
					region_choice->permutation_index, wanted_name, value, false, NUMBEROF(choices), &count, choices);
			}
			choice_index = permutation_choice_pick_weighted(count, choices);
			if (choice_index != NONE)
			{
				s_permutation_choice *choice = &choices[choice_index];

				permutation_indices[region_index] = (char)choice->permutation_index;
				region_choice->permutation_index = (char)choice->index;
				if ((char)region_choice->name != choice->name)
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
						parameters.scale_a_function = 0x30005a6;
						parameters.scale_b_function = 0x30005a6;
						parameters.flags = 3;
						region_choice->effect_index = effect_new_from_parameters(&parameters);
					}
				}
				region_choice->name = (byte)choice->name;
				region_choice->state_flags = (byte)choice->state_flags;
				result = true;
			}
		}
	}
	return result;
}
