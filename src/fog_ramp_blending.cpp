// @flags /O2 /arch:SSE /Gr
/* Changes the fog of the clusters near a viewer by the scenario's ramps, so that a level can turn one fog
   into another over time. */

#include "base_definitions.h"
#include "globals.h"
#include "scenario_ramps.h"
#include <string.h>
#include "fog_ramp_blending.h"

/* A cluster near the viewer. previous_index is the place of its changed fog in the output, or NONE. */
struct s_fog_cluster_distance
{
	long cluster_index;
	real distance;
	byte unknown08[0xc];
	long previous_index;
};

/* Each link names a target fog and the ramp that controls its weight from 0 to 1. */
struct s_fog_entry_ramp_link
{
	byte field_0[0xc];
	short fog_entry_index;
	short interpolator_index;
};

struct s_fog_entry
{
	byte field_0[0xd8];
	long ramp_link_count;
	s_fog_entry_ramp_link *ramp_links;
	byte field_e0[0x14];
};

struct s_scenario_fog_entries_view
{
	byte field_0[0x340];
	long fog_entry_count;
	s_fog_entry *fog_entries;
	byte field_348[0x3c0 - 0x348];
	long interpolator_count;
};

/* Returns NULL if the fog index is out of range. */
static inline s_fog_entry *entry_at_index(s_scenario_fog_entries_view *table, long index)
{
	s_fog_entry *entry = NULL;
	if (index >= 0 && index < table->fog_entry_count)
		entry = &table->fog_entries[index];
	return entry;
}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// Writes one copy per cluster with a positive ramp total and returns the number written.
// Ramp outputs weight the average of the linked fogs. The original fog keeps the product
// of the unused fractions (1 minus each output). Other fields stay unchanged.
// @retail 0x12eb00
long fog_clusters_apply_ramps(long count, s_fog_cluster_distance *clusters, s_fog_entry *output)
{
	long blended_count = 0;
	/* Each pair gives a byte offset and byte count within the fog entry. */
	long value_ranges[18][2] = {
		{4, 12}, {0x10, 4}, {0x18, 4}, {0x1c, 4}, {0x20, 4}, {0x24, 12},
		{0x34, 4}, {0x38, 4}, {0x3c, 4}, {0x44, 12}, {0x50, 4}, {0x54, 4},
		{0x58, 4}, {0x88, 24}, {0xa0, 4}, {0xa4, 4}, {0xa8, 4}, {0xac, 4}
	};
	if (g_scenario)
	{
		for (long i = 0; i < count; i++)
		{
			byte *structure_cluster = *(byte **)((byte *)g_loaded_level_section + 0xa0) + clusters[i].cluster_index * 0xb0;
			s_fog_entry *base_entry = NULL;
			if (*(signed char *)(structure_cluster + 0x6f) != NONE)
				base_entry = entry_at_index((s_scenario_fog_entries_view *)g_scenario, *(signed char *)(structure_cluster + 0x6f));
			if (base_entry && base_entry->ramp_link_count > 0)
			{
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
					if (PIN(link->fog_entry_index, 0, ((s_scenario_fog_entries_view *)g_scenario)->fog_entry_count - 1) == link->fog_entry_index &&
						PIN(link->interpolator_index, 0, ((s_scenario_fog_entries_view *)g_scenario)->interpolator_count - 1) == link->interpolator_index)
					{
						real amount = scenario_ramp_evaluate_current(link->interpolator_index);
						amount = PIN(amount, 0.0f, 1.0f);
						total_amount += amount;
						amounts[link_index] = amount;
						base_share = base_share * (1.0f - amount);
					}
				}
				if (total_amount > 0.0f)
				{
					s_fog_entry average;
					memset(&average, 0, sizeof(average));
					real inverse_total = 1.0f / total_amount;
					for (link_index = 0; link_index < base_entry->ramp_link_count; link_index++)
					{
						real weight = amounts[link_index];
						if (weight > 0.0f)
						{
							long linked_entry_index = base_entry->ramp_links[link_index].fog_entry_index;
							s_fog_entry *linked_entry = entry_at_index((s_scenario_fog_entries_view *)g_scenario, linked_entry_index);
							for (long range_index = 0; range_index < 18; range_index++)
							{
								for (long range_offset = 0; range_offset < value_ranges[range_index][1]; range_offset += 4)
								{
									long value_offset = value_ranges[range_index][0] + range_offset;
									*(real *)((byte *)&average + value_offset) += *(real *)((byte *)linked_entry + value_offset) * weight * inverse_total;
								}
							}
						}
					}
					clusters[i].previous_index = blended_count;
					output[blended_count] = *base_entry;
					for (long output_range_index = 0; output_range_index < 18; output_range_index++)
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
