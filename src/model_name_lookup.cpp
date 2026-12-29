// @flags /O2 /Gr
// These lookups turn variant, region and permutation names from objects and scripts
// into indices within a given model.
// A region is a named part of the model. A permutation is one choice for that part.
// A variant selects which choices can appear together. The model lists variants and
// regions separately. Each region has its own list of permutations.

#include "base_definitions.h"
#include "globals.h"
#include "model_name_lookup.h"
#include "model_tag.h"
#include "render_model_tag.h"

// Returns the index of the named variant in the model, or NONE if no variant matches.
// An empty name selects the first variant if the model has one.
// @retail 0x16d180
long model_find_variant(long model_index, string_handle name)
{
	long variant_slot_found = NONE;

	if (model_index != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;

		if (name == _string_id_none)
		{
			if (model->variant_count > 0)
			{
				variant_slot_found = 0;
			}
		}
		else
		{
			for (long i = 0; i < model->variant_count; i++)
			{
				if (model->variants[i].name == name)
				{
					variant_slot_found = i;
					break;
				}
			}
		}
	}

	return variant_slot_found;
}

// Returns the index of the named region in the model, or NONE if no region matches.
// Regions have no default. An empty name fails the lookup.
// @retail 0x16d1d0
long model_find_region(long model_index, string_handle name)
{
	long result = NONE;

	if (model_index != NONE && name != _string_id_none)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;

		for (long i = 0; i < model->region_count; i++)
		{
			if (model->region_mappings[i].name == name)
			{
				result = i;
				break;
			}
		}
	}

	return result;
}

// Returns the index of the named permutation within the region, or NONE if none matches.
// The caller supplies a valid region index or NONE. An empty name selects no permutation.
// @retail 0x16d220
long model_region_find_permutation(long region_index, long model_index, string_handle name)
{
	long result = NONE;

	if (model_index != NONE && region_index != NONE && name != _string_id_none)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
		s_model_region_mapping *region = &model->region_mappings[region_index];

		for (long i = 0; i < region->permutation_count; i++)
		{
			if (region->permutations[i].name == name)
			{
				result = i;
				break;
			}
		}
	}

	return result;
}
