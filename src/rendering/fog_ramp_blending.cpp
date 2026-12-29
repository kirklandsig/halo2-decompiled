// @flags /O2 /arch:SSE /Gr
/* Changes the fog of the clusters (regions of the level) near a viewer by the scenario's ramps, so that a level
   can turn one fog into another over time. Each ramp is an interpolator of the scenario, a value that
   moves over time (scenario_value_interpolation.h). It supplies the weight of a linked fog. */

#include "base_definitions.h"
#include "globals.h"
#include "scenario_value_interpolation.h"
#include <stddef.h>
#include <string.h>
#include "fog_ramp_blending.h"
#include "fog_records.h"
#include "structure_geometry.h"
#include "value_limits.h"
#include "port_differences.h"

/* Returns the scenario's fog entry at index, or NULL if the index is out of range. */
static inline s_fog_entry *entry_at_index(s_loaded_scenario *scenario, long index)
{
	s_fog_entry *entry = NULL;
	if (index >= 0 && index < scenario->fog_entry_count)
		entry = &scenario->fog_entries[index];
	return entry;
}

enum
{
	k_fog_value_range_count = 18,
	k_fog_ramp_link_limit = 2
};

// Each range covers consecutive real components of s_fog_entry.
struct s_fog_value_range
{
	long offset;
	long size;
};

// The range table selects one real at a time by its byte offset, including each channel of a color.
#define FOG_COMPONENT(entry, offset) (*(real *)((byte *)(entry) + (offset)))
#define FOG_VALUE(field) {offsetof(s_fog_entry, field), sizeof(((s_fog_entry *)0)->field)}

// Blends the fog entry of each cluster with the fogs that its ramps are changing it into.
// Writes one blended copy to output per cluster with a positive ramp total, sets ramped_entry_index
// on that cluster and returns the number written. The native port stops after 24 copies.
// Ramp outputs weight the average of the linked fogs. The original fog keeps the product
// of the unused fractions (1 minus each output). Fields outside value_ranges stay unchanged.
// @retail 0x12eb00
long fog_clusters_apply_ramps(long count, s_fog_cluster_distance *clusters, s_fog_entry *output)
{
	long blended_count = 0;
	// Only these fields interpolate. The copy keeps the base entry's flags, sheet tag, gamma and bloom settings and links.
	s_fog_value_range value_ranges[k_fog_value_range_count] =
	{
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
		for (long nearby_cluster_index = 0; nearby_cluster_index < count; nearby_cluster_index++)
		{
			s_level_cluster *level_cluster = &g_loaded_level_section->clusters[clusters[nearby_cluster_index].cluster_index];
			s_fog_entry *base_entry = NULL;
			if (level_cluster->fog_entry_index != NONE)
				base_entry = entry_at_index(g_scenario, level_cluster->fog_entry_index);
			if (base_entry && base_entry->ramp_link_count > 0)
			{
				// Each active ramp takes a fraction of the base fog that remains.
				long link_index;
				real total_amount = 0.0f;
				real base_share = 1.0f;
				// At most two links per fog fit here. The caller has room for 24 ramped clusters,
				// even when several clusters use the same base fog. The console checks neither
				// limit. The PC version stops at each.
				real amounts[k_fog_ramp_link_limit];
				memset(amounts, 0, sizeof(amounts));
				for (link_index = 0; link_index < base_entry->ramp_link_count; link_index++)
				{
					PORT_BREAK_WITH_NOTE_IF(link_index >= k_fog_ramp_link_limit,
						"a fog of this level changes into more than 2 others: the rest is left out");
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
					PORT_BREAK_WITH_NOTE_IF(blended_count >= k_ramped_fog_entry_limit,
						"more than 24 places around the viewer have a fog that changes: the rest keep theirs");
					// Normalize the linked fogs by their combined weight.
					s_fog_entry average;
					memset(&average, 0, sizeof(average));
					real inverse_total = 1.0f / total_amount;
					for (link_index = 0; link_index < base_entry->ramp_link_count; link_index++)
					{
						PORT_BREAK_IF(link_index >= k_fog_ramp_link_limit);
						real weight = amounts[link_index];
						if (weight > 0.0f)
						{
							long linked_entry_index = base_entry->ramp_links[link_index].fog_entry_index;
							s_fog_entry *linked_entry = entry_at_index(g_scenario, linked_entry_index);
							for (long range_index = 0; range_index < k_fog_value_range_count; range_index++)
							{
								for (long range_offset = 0; range_offset < value_ranges[range_index].size;
									range_offset += (long)sizeof(real))
								{
									long value_offset = value_ranges[range_index].offset + range_offset;
									FOG_COMPONENT(&average, value_offset) +=
										FOG_COMPONENT(linked_entry, value_offset) * weight * inverse_total;
								}
							}
						}
					}
					// Record the copy's index on the cluster and blend between the base entry and the linked average.
					clusters[nearby_cluster_index].ramped_entry_index = blended_count;
					output[blended_count] = *base_entry;
					for (long output_range_index = 0; output_range_index < k_fog_value_range_count; output_range_index++)
					{
						for (long output_range_offset = 0; output_range_offset < value_ranges[output_range_index].size;
							output_range_offset += (long)sizeof(real))
						{
							long output_value_offset = value_ranges[output_range_index].offset + output_range_offset;
							FOG_COMPONENT(&output[blended_count], output_value_offset) =
								FOG_COMPONENT(&average, output_value_offset) * (1.0f - base_share) +
								FOG_COMPONENT(base_entry, output_value_offset) * base_share;
						}
					}
					blended_count++;
				}
			}
		}
	}
	return blended_count;
}
