// @flags /O2 /arch:SSE /Gr
/* Changes the fog of the clusters near a viewer by the scenario's ramps, so that a level can turn one fog
   into another over time. */

#include "base_definitions.h"
#include "globals.h"
#include "scenario_value_interpolation.h"
#include <string.h>
#include "fog_ramp_blending.h"
#include "fog_records.h"
#include "structure_geometry.h"

/* Returns NULL if the fog index is out of range. */
static inline s_fog_entry *entry_at_index(s_loaded_scenario *scenario, long index)
{
	s_fog_entry *entry = NULL;
	if (index >= 0 && index < scenario->fog_entry_count)
		entry = &scenario->fog_entries[index];
	return entry;
}

enum { k_fog_value_range_count = 18 };
#define FOG_VALUE(field) {offsetof(s_fog_entry, field), sizeof(((s_fog_entry *)0)->field)}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// Writes one copy per cluster with a positive ramp total and returns the number written.
// Ramp outputs weight the average of the linked fogs. The original fog keeps the product
// of the unused fractions (1 minus each output). Other fields stay unchanged.
// @retail 0x12eb00
long fog_clusters_apply_ramps(long count, s_fog_cluster_distance *clusters, s_fog_entry *output)
{
	long blended_count = 0;
	/* The values that are blended: the place of each run of numbers in the fog entry and its size */
	long value_ranges[k_fog_value_range_count][2] = {
		FOG_VALUE(first_layer_color), FOG_VALUE(blend_distance), FOG_VALUE(first_layer_amount),
		FOG_VALUE(first_layer_start), FOG_VALUE(first_layer_end),
		FOG_VALUE(second_layer_color), FOG_VALUE(second_layer_amount),
		FOG_VALUE(second_layer_start), FOG_VALUE(second_layer_end),
		FOG_VALUE(plane_blend_color), FOG_VALUE(plane_blend_amount),
		FOG_VALUE(plane_blend_weight), FOG_VALUE(plane_blend_offset),
		{offsetof(s_fog_entry, sheets.color), 2 * sizeof(color3f)}, /* and the secondary color */
		FOG_VALUE(sheets.minimum_amount), FOG_VALUE(sheets.maximum_amount),
		FOG_VALUE(sheets.start_distance), FOG_VALUE(sheets.end_distance)
	};
	if (g_scenario)
	{
		for (long i = 0; i < count; i++)
		{
			s_level_cluster *structure_cluster = &g_loaded_level_section->clusters[clusters[i].cluster_index];
			s_fog_entry *base_entry = NULL;
			if (structure_cluster->fog_entry_index != NONE)
				base_entry = entry_at_index(g_scenario, structure_cluster->fog_entry_index);
			if (base_entry && base_entry->ramp_link_count > 0)
			{
				// How far each ramp is
				long link_index;
				real total_amount = 0.0f;
				real base_share = 1.0f;
				// Storage assumes at most two links per fog and enough output entries for all copies.
				// Neither limit is checked.
				real amounts[2];
				memset(amounts, 0, sizeof(amounts));
				for (link_index = 0; link_index < base_entry->ramp_link_count; link_index++)
				{
					s_fog_entry_ramp_link *link = &base_entry->ramp_links[link_index];
					if (PIN(link->fog_entry_index, 0, g_scenario->fog_entry_count - 1) == link->fog_entry_index &&
						PIN(link->interpolator_index, 0, g_scenario->interpolator_count - 1) == link->interpolator_index)
					{
						real amount = interpolator_evaluate_current(link->interpolator_index);
						amount = PIN(amount, 0.0f, 1.0f);
						total_amount += amount;
						amounts[link_index] = amount;
						base_share = base_share * (1.0f - amount);
					}
				}
				if (total_amount > 0.0f)
				{
					// The average of the linked fogs, by their amounts
					s_fog_entry average;
					memset(&average, 0, sizeof(average));
					real inverse_total = 1.0f / total_amount;
					for (link_index = 0; link_index < base_entry->ramp_link_count; link_index++)
					{
						real weight = amounts[link_index];
						if (weight > 0.0f)
						{
							long linked_entry_index = base_entry->ramp_links[link_index].fog_entry_index;
							s_fog_entry *linked_entry = entry_at_index(g_scenario, linked_entry_index);
							for (long range_index = 0; range_index < k_fog_value_range_count; range_index++)
							{
								for (long range_offset = 0; range_offset < value_ranges[range_index][1]; range_offset += 4)
								{
									long value_offset = value_ranges[range_index][0] + range_offset;
									*(real *)((byte *)&average + value_offset) += *(real *)((byte *)linked_entry + value_offset) * weight * inverse_total;
								}
							}
						}
					}
					// The copy, between that average and the original fog
					clusters[i].ramped_entry_index = blended_count;
					output[blended_count] = *base_entry;
					for (long output_range_index = 0; output_range_index < k_fog_value_range_count; output_range_index++)
					{
						for (long output_range_offset = 0; output_range_offset < value_ranges[output_range_index][1]; output_range_offset += 4)
						{
							long output_value_offset = value_ranges[output_range_index][0] + output_range_offset;
							*(real *)((byte *)&output[blended_count] + output_value_offset) = *(real *)((byte *)&average + output_value_offset) * (1.0f - base_share) + *(real *)((byte *)base_entry + output_value_offset) * base_share;
						}
					}
					blended_count++;
				}
			}
		}
	}
	return blended_count;
}
