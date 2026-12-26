// @flags /O2 /Gr
// A model tag lists variants and regions. Each region has its own list of permutations.
// These lookups translate the names used by objects and scripts into indices in those lists.

#include "base_definitions.h"
#include "globals.h"
#include "model_name_lookup.h"
#include "model_tag.h"
#include "render_model_tag.h"

// An empty name selects the first variant if the model has one. An unknown name returns NONE.
// @retail 0x16d180
long model_find_variant(long model_index, string_handle name)
{
	long variant_slot_found = NONE;

	if (model_index != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_model_tag_index_mask].bytes;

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

// Regions have no default. An empty name fails the lookup.
// @retail 0x16d1d0
long model_find_region(long model_index, string_handle name)
{
	long result = NONE;

	if (model_index != NONE && name != _string_id_none)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_model_tag_index_mask].bytes;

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

// The caller supplies a valid region index or NONE. An empty name selects no permutation.
// @retail 0x16d220
long model_region_find_permutation(long region_index, long model_index, string_handle name)
{
	long result = NONE;

	if (model_index != NONE && region_index != NONE && name != _string_id_none)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_model_tag_index_mask].bytes;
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
